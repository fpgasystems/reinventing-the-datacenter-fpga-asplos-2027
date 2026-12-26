// aie_gemm_i16 (kernel shared with aie_gemm_bf16q) kernels (see kernels.h; arithmetic contract in gemm_fmt.h; tool findings in
// opendpu: gemm_coord/NOTE_int_mac.md).
//
// The MAC. mac16(acc, v32int16 x, .., v16int16 z, zstart, ..) = 16 lanes of acc48, 2 products per lane. Used here as
//     lane l += x[2l] * z[2m] + x[2l+1] * z[2m+1]            (xoffsets 0x06040200 / 0x0e0c0a08, xsquare 0x3210,
//                                                             zoffsets 0, zstep 1, zstart = 2m)
// x = one 32-byte block of A (row r in lane r, k = 2m and 2m+1), z = the 16 B elements of the step: one MAC per stream
// word (2 elements) of B, 8 MACs per step, and lane r IS the running sum of row r: no lane reduction, the exact 48-bit
// sum of a row is one accumulator lane. chess packs a step into 8 instructions (1 block load + 1 MAC each); the two
// 128-bit stream reads of B go straight into the halves of the z register and are forwarded from there.
#include <adf.h>
#include "kernels.h"

#define GEMM_POS_FIRST 0
#define GEMM_POS_MID 1
#define GEMM_POS_LAST 2

#define GEMM_MAC(m)                                                             \
    X = upd_w(X, 0, *pa++);                                                     \
    acc = mac16(acc, X, 0, 0x06040200, 0x0e0c0a08, 0x3210, Z, 2 * (m), 0x0, 0x0, 1)
// read 8 elements of B into half h of Z and forward them
#define GEMM_RD(h)                                                              \
    Z = upd_v(Z, h, as_v8int16(readincr_v4(din)));                              \
    if constexpr (POS != GEMM_POS_LAST) { writeincr_v4(dout, as_v4int32(ext_v(Z, h))); }

// ---------------------------------------------------------------------------------------------------------------
// Results travel on the cascade (tile to neighbour), NOT on a second stream: a core moves one 32-bit stream word in
// and one out per cycle, and the out slot is taken by the B forward (NOTE_bf16_stream_budget.md). Scheme of the float
// kernel (aie_gemm_bf16): every tile runs ONE uniform loop per column with one cascade beat per step (GEMM_KS beats
// per column) and no cascade access at the column boundary. A beat = the 6 results of one tile (int32 = row sum
// >> 10, lanes 0..5 of a 256-bit vector; the cascade port type is accfloat = a plain vector register). In step 0
// a tile sends its own results of the previous column, then what it received one step earlier (the
// first tile: don't-care beats):  tile t sends  [r(t), r(t-1), ..., r(0), don't care ...]
// so the last tile receives the results of column j during column j+1, in reverse chain order. It stores every beat
// in a 32-byte slot (pointer going down: slot t = tile t; the don't-care beats land
// in the head room) and sends the GEMM_NT slots out as 32-bit words during column j+2, 4 words per step.
#ifndef GEMM_CW_POS
#define GEMM_CW_POS 1
#endif
#ifndef GEMM_CR_POS
#define GEMM_CR_POS 1
#endif
#ifndef GEMM_SHIFT
#define GEMM_SHIFT 0      /* i16: lsrs(.., 0) = low 32 bits of the 48-bit row sum (wraparound); bf16q: 10 */
#endif
// Cascade timing (aiesimulator VCD, NOTE_int_mac.md): the cascade holds ONE beat, so the write of beat k+1 stalls the
// sender until the receiver has taken beat k. chess passes a beat through a tile as fast as it can (read strobe,
// write strobe one cycle later), and with the stream lag of a hop (16 cycles = exactly two steps) the receiver then
// takes a beat 7 cycles after it was written, ONE cycle before the next write: any jitter of the receiver stalls the
// sender, the stall delays the sender's B forward, the receiver starves and reads late again (self-sustaining,
// 3 cycles per 2 steps). GEMM_CDLY real register copies (distinct vector registers) between the read and the write
// move the write to the end of the step, so that a beat is taken ~4 cycles after it was written.
#ifndef GEMM_CDLY
#define GEMM_CDLY 3
#endif
#ifndef GEMM_HD0_ST         /* whole 256-bit vector registers (the MAC uses wr0 = A block, wc0 = B elements, bm1) */
#define GEMM_HD0_ST chess_storage(wd0)
#define GEMM_HD1_ST chess_storage(wd1)
#define GEMM_HD2_ST chess_storage(wr2)
#define GEMM_HD3_ST chess_storage(wr3)
#endif
// GEMM_HPASS: a received beat on its way from held (cascade input register) to GEMM_HOUT (sent in the next step)
#if GEMM_CDLY == 0
#define GEMM_HOUT held
#define GEMM_HPASS()
#elif GEMM_CDLY == 1
#define GEMM_HOUT hd1
#define GEMM_HPASS() hd1 = held;
#elif GEMM_CDLY == 2
#define GEMM_HOUT hd2
#define GEMM_HPASS() hd1 = held; hd2 = hd1;
#else
#define GEMM_HOUT hd3
#define GEMM_HPASS() hd1 = held; hd2 = hd1; hd3 = hd2;
#endif
#define GEMM_CW()                                                               \
    if constexpr (POS != GEMM_POS_LAST) { writeincr(cout, GEMM_HOUT); }
#define GEMM_CR(EMIT)                                                           \
    if constexpr (POS == GEMM_POS_FIRST) {                                      \
        GEMM_HOUT = as_v8float(as_v8int32(ext_w(X, 0)));    /* a don't-care beat: the A block in flight */ \
    } else if constexpr (POS == GEMM_POS_MID) {                                 \
        held = readincr_v8(cin);                                                \
        GEMM_HPASS();                                                           \
    } else {                                                                    \
        *pw-- = readincr_v8(cin);                                               \
        if (EMIT) {                                                             \
            /* 4 result words per step out of 32-byte slots that hold 6: the words of a column are slot words   \
               0 1 2 3 | 4 5 8 9 | 10 11 12 13 | 16 .. : the pointer steps +1 +ix +1 +iz with (ix, iz) = (1, 1), \
               (3, 1), (1, 3) in turn = three increments rotating (a loop body of 3 steps instead lets chess issue \
               the three cascade reads back to back, which stalls the upstream tile) */ \
            writeincr(rout, *pr); pr += 1;                                      \
            writeincr(rout, *pr); pr += ix;                                     \
            writeincr(rout, *pr); pr += 1;                                      \
            writeincr(rout, *pr); pr += iz;                                     \
            { const int it = ix; ix = iy; iy = iz; iz = it; }                   \
        }                                                                       \
    }
#define GEMM_CAS(p, EMIT)                                                       \
    if constexpr (GEMM_CW_POS == (p)) { GEMM_CW(); }                            \
    if constexpr (GEMM_CR_POS == (p)) { GEMM_CR(EMIT); }

// One 16-element step, rotated: the MACs 0..3 use the half 0 of Z read in the previous step while half 1 is read and
// forwarded; MACs 4..7 use half 1 while half 0 of the NEXT step is read (RD0 = false: the last step of the last column).
#define GEMM_STEP(RD0, EMIT)                                                    \
    {                                                                           \
        GEMM_CAS(0, EMIT);                                                      \
        GEMM_MAC(0);                                                            \
        GEMM_RD(1);                                                             \
        GEMM_CAS(1, EMIT);                                                      \
        GEMM_MAC(1); GEMM_MAC(2); GEMM_MAC(3);                                  \
        GEMM_MAC(4);                                                            \
        if (RD0) { GEMM_RD(0); }                                                \
        GEMM_CAS(2, EMIT);                                                      \
        GEMM_MAC(5); GEMM_MAC(6); GEMM_MAC(7);                                  \
        GEMM_CAS(3, EMIT);                                                      \
    }

// A straight-line step (the end of the last column only), with the blocking accesses in a fixed order. A stalled core
// also freezes a 128-bit stream write that is still going out (4 cycles), so a cascade write must never follow a B
// forward within 4 cycles when the neighbour needs that data before it can take the previous beat: that is a deadlock
// (seen in aiesimulator: first tile waiting on the cascade, second on the stream). Order used:
//   first / mid : MAC(0), B read + forward | 7 MACs | cascade write, cascade read
//   last        : cascade read (+ results out) | the MACs and the B reads
// In the hardware loop the same holds by construction (cascade write in the last instruction of the step, 4 cycles
// after the forward of the data the neighbour needs for its matching read).
#define GEMM_STEP_SL(RD0, EMIT)                                                 \
    if constexpr (POS == GEMM_POS_LAST) {                                       \
        GEMM_CR(EMIT);                                                          \
        chess_separator_scheduler();                                            \
        GEMM_MAC(0); GEMM_RD(1); GEMM_MAC(1); GEMM_MAC(2); GEMM_MAC(3);         \
        GEMM_MAC(4);                                                            \
        if (RD0) { GEMM_RD(0); }                                                \
        GEMM_MAC(5); GEMM_MAC(6); GEMM_MAC(7);                                  \
        chess_separator_scheduler();                                            \
    } else {                                                                    \
        GEMM_MAC(0); GEMM_RD(1);                                                \
        chess_separator_scheduler();                                            \
        GEMM_MAC(1); GEMM_MAC(2); GEMM_MAC(3); GEMM_MAC(4);                     \
        if (RD0) { GEMM_RD(0); }                                                \
        GEMM_MAC(5); GEMM_MAC(6); GEMM_MAC(7);                                  \
        chess_separator_scheduler();                                            \
        GEMM_CW(); GEMM_CR(false);                                                  \
        chess_separator_scheduler();                                            \
    }

template <int POS>
static inline __attribute__((always_inline)) void gemm_body(gemm_state &s, int32 *const res, const int c,
                                                            input_stream<int32> *din, input_cascade<float> *cin,
                                                            output_stream<int32> *dout, output_cascade<float> *cout,
                                                            output_stream<int32> *rout)
{
    // ---- A: keep the first 6 rows (row r, k pair m -> 32-bit word r of block m), forward the rest of the block
    for (unsigned r = 0; r < GEMM_RPT; r++) chess_loop_range(GEMM_RPT, GEMM_RPT)
    {
        int32 *restrict p = (int32 *)&s.a[0] + r;
        for (unsigned m = 0; m < GEMM_KP; m++) chess_prepare_for_pipelining chess_loop_range(8, )
        {
            *p = readincr(din);
            p += 8;
        }
    }
    if constexpr (POS != GEMM_POS_LAST) {
        const unsigned nfw = (GEMM_NT - 1 - c) * GEMM_RPT * (GEMM_KP / 4);
        for (unsigned i = 0; i < nfw; i++) chess_prepare_for_pipelining chess_loop_range(8, )
            writeincr_v4(dout, readincr_v4(din));
    }

    // ---- B columns
    v32int16 X = null_v32int16();
    v16int16 Z = null_v16int16();
    v8float GEMM_HD0_ST held = null_v8float();                                  // first / mid: the beat received last
    v8float GEMM_HD1_ST hd1 = null_v8float();                                   // ... and its way to the cascade output
    v8float GEMM_HD2_ST hd2 = null_v8float();
    v8float GEMM_HD3_ST hd3 = null_v8float();
    // last tile: two result buffers. bx = the one the next column's results go to, by = the other (complete, being
    // sent). Before column 0 the (don't-care) beats go to buffer 0.
    int32 *restrict bx = res + GEMM_RES_WORDS + GEMM_RES_HEAD;
    int32 *restrict by = res + GEMM_RES_HEAD;
    v8float *restrict pw = (v8float *)(by + 8 * (c - 1));                       // where the next beat goes
    int ix = 1, iy = 3, iz = 1;                                                 // result pointer increments
    const int32 *restrict pr = by;                                              // next result word to send

// One column = GEMM_KS steps, ALL of them in the hardware loop (the cascade holds one beat, so the beats must keep
// their 8-cycle rhythm across the column boundary: a straight-line step lets chess move its cascade accesses next to
// those of the following step, and every tile then stalls its neighbour at every boundary), then the boundary: own
// sums >> 10 -> next beat / result slot. Only the last column of the GEMM ends with a straight-line step (it reads
// no further B data).
// Last tile: the results of column j-2 go out during column j, 4 words per step in the first GEMM_NE steps (with
// 50 tiles and 75 steps that is every step of the column: one uniform loop, as in the other tiles). The chain runs
// at the pace of its slowest tile, so the last tile's column boundary is kept as short as the others': no branch on
// the column number (three column loops: 2 columns without results, the columns in between, the last column), the
// buffers swap by pointer.
#define GEMM_NE ((GEMM_NT * GEMM_RPT) / 4)
// EMIT: results go out (last tile, columns >= 2); TAIL = 1: the last column of the GEMM
#define GEMM_COLUMN(EMIT, TAIL)                                                 \
    {                                                                           \
        const v16int16 *restrict pa = (const v16int16 *)&s.a[0];                \
        v16acc48 acc = null_v16acc48();                                         \
        if constexpr (POS == GEMM_POS_LAST && (EMIT)) {                         \
            if constexpr ((GEMM_NE % 3) != 0) { ix = 1; iy = 3; iz = 1; }       \
            for (unsigned i = 0; i < ((GEMM_NE + (TAIL) > GEMM_KS) ? GEMM_NE - 1 : GEMM_NE); i++) \
                chess_prepare_for_pipelining chess_loop_range(8, )              \
            {                                                                   \
                GEMM_STEP(true, true);                                          \
            }                                                                   \
            if constexpr (GEMM_NE < GEMM_KS) {                                  \
                for (unsigned i = GEMM_NE; i < GEMM_KS - (TAIL); i++) chess_prepare_for_pipelining chess_loop_range(1, ) \
                {                                                               \
                    GEMM_STEP(true, false);                                     \
                }                                                               \
            }                                                                   \
            if constexpr ((TAIL) != 0) {                                        \
                GEMM_STEP_SL(false, GEMM_NE == GEMM_KS);                        \
            }                                                                   \
        } else {                                                                \
            for (unsigned i = 0; i < GEMM_KS - (TAIL); i++) chess_prepare_for_pipelining chess_loop_range(8, ) \
            {                                                                   \
                GEMM_STEP(true, false);                                         \
            }                                                                   \
            if constexpr ((TAIL) != 0) {                                        \
                GEMM_STEP_SL(false, false);                                     \
            }                                                                   \
        }                                                                       \
        if constexpr (POS == GEMM_POS_LAST) {                                   \
            /* results of this column: buffer bx (the upstream beats arrive during the next column, which sends \
               the other buffer = the results of the column before this one) */ \
            int32 *restrict nb = bx;                                            \
            *(v8int32 *)(nb + c8) = lsrs(ext_lo(acc), GEMM_SHIFT);              \
            pw = (v8float *)(nb + c8 - 8);                                      \
            pr = by;                                                            \
            bx = by;                                                            \
            by = nb;                                                            \
        } else {                                                                \
            GEMM_HOUT = as_v8float(lsrs(ext_lo(acc), GEMM_SHIFT));              \
        }                                                                       \
    }

    const int c8 = 8 * c;
    GEMM_RD(0);
    if constexpr (POS == GEMM_POS_LAST) {
        for (unsigned j = 0; j < 2; j++) chess_loop_range(2, 2)
            GEMM_COLUMN(false, 0);
        for (unsigned j = 2; j < GEMM_NB - 1; j++) chess_loop_range(1, )
            GEMM_COLUMN(true, 0);
        GEMM_COLUMN(true, 1);
    } else {
        for (unsigned j = 0; j < GEMM_NB - 1; j++) chess_loop_range(2, )
            GEMM_COLUMN(false, 0);
        GEMM_COLUMN(false, 1);
    }

    // ---- after the last column: its results are still on the cascade
    if constexpr (POS == GEMM_POS_FIRST) {
        for (unsigned i = 0; i < GEMM_KS; i++) chess_loop_range(2, )
        {
            writeincr(cout, GEMM_HOUT);                              // own sums, then don't-care beats
        }
    } else if constexpr (POS == GEMM_POS_MID) {
        for (unsigned i = 0; i < GEMM_KS; i++) chess_loop_range(2, )
        {
            writeincr(cout, GEMM_HOUT);
            GEMM_HOUT = readincr_v8(cin);
        }
    } else {
        // pr = the results of column NB-2, complete; by = those of column NB-1, the upstream beats (pw) still to come
        for (unsigned i = 0; i < GEMM_NT; i++) chess_loop_range(2, )
        {
            for (unsigned k = 0; k < GEMM_RPT; k++) writeincr(rout, pr[k]);
            pr += 8;
        }
        for (unsigned i = 0; i < GEMM_KS; i++) chess_loop_range(2, )
            *pw-- = readincr_v8(cin);
        chess_separator_scheduler();
        pr = by;
        for (unsigned i = 0; i < GEMM_NT; i++) chess_loop_range(2, )
        {
            for (unsigned k = 0; k < GEMM_RPT; k++) writeincr(rout, pr[k]);
            pr += 8;
        }
    }
}

void gemm_first::run(input_stream<int32> *din, output_stream<int32> *dout, output_cascade<float> *cout)
{
    gemm_body<GEMM_POS_FIRST>(s, nullptr, 0, din, nullptr, dout, cout, nullptr);
}

void gemm_mid::run(input_stream<int32> *din, input_cascade<float> *cin, output_stream<int32> *dout,
                   output_cascade<float> *cout)
{
    gemm_body<GEMM_POS_MID>(s, nullptr, c, din, cin, dout, cout, nullptr);
}

void gemm_last::run(input_stream<int32> *din, input_cascade<float> *cin, output_stream<int32> *rout)
{
    gemm_body<GEMM_POS_LAST>(s, &res[0], c, din, cin, nullptr, nullptr, rout);
}
