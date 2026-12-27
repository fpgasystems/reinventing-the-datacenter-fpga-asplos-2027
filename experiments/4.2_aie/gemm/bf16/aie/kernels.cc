// aie_gemm_bf16 kernels (see kernels.h, gemm_bf16_ref.h for the arithmetic contract).
#include <adf.h>
#include <aie_api/aie.hpp>
#include <aie_api/aie_adf.hpp>
#include "kernels.h"

// bf16 -> fp32 is exact: the 16 bits become the top half of a 32-bit lane, the low half is 0.
// A-load version (not time critical): one VSEL over {8 bf16, zeros}; in 16-bit lanes the even output lanes come from
// the zero lanes (xstart 8), the odd ones from the data in order (2 lanes per offset byte; the square picks which of
// the 4 candidates).
static inline __attribute__((always_inline)) v8float widen8(const v8int16 v)
{
    const v32int16 x = upd_v(null_v32int16(), 0, v);
    const v32int16 t = select32(0xaaaaaaaa, x, 8, 0x00000000, 0x00000000, 0x0000, 0, 0x03020100, 0x00000000, 0x1000);
    return as_v8float(as_v8int32(ext_w(t, 0)));
}

// Register plan of the column loop. AIE1 has 8 256-bit vector registers (wr0..3, wc0..1, wd0..1) and
// (instruction_tree.json of the 2022.1 processor model, vec_float / vec_select):
//   VFPMAC  acc and dst in {wr2, wr3, wd0, wd1}; x operand from ya (wr0..wr3) or yd (wd0, wd1, wr2, wr3);
//           z operand in wc0 / wc1
//   VSEL    source ya / yd, destination xc (wc0:wc1) or xd (wd0:wd1); never in the same instruction as a VFPMAC
// The three accumulators take three of the four acc registers (wr2, wr3, wd1; wd0 carries the cascade beat), and
// chess allocates a 512-bit operand as a whole, so everything else shares ONE 512-bit variable X in xa:
//   wr0 (lower half) = 16 bf16 of B = two 128-bit stream beats (128-bit inserts)
//   wr1 (upper half) = the A vector of the next MAC (256-bit load). A is stored widened, so the even 16-bit lanes
//                      of wr1 are always zero: they are the zero source of the VSEL.
//   xc = VSEL output: wc0 / wc1 = the 16 B elements widened = z operands of the 6 MACs
// One step = 16 elements = 8 stream cycles = 1 VSEL + 6 VFPMAC (7 of the 8 vector-op slots). With one VSEL per
// 8 elements the loop needs 4 slots in 4 cycles and chess schedules it in 5.
#ifndef GEMM_R0
#define GEMM_R0 wr2
#define GEMM_R1 wr3
#define GEMM_R2 wd1
#endif
#define GEMM_ST(r) chess_storage(r)
#ifndef GEMM_XST
#define GEMM_XST chess_storage(xa)
#endif

#ifndef GEMM_WST
#define GEMM_WST chess_storage(xc)
#endif
#define GEMM_SEL(X) select32(0xaaaaaaaa, X, 16, 0x00000000, 0x00000000, 0x0000, 0, 0x03020100, 0x07060504, 0x1000)
#define GEMM_MAC(acc, pa, w)                                                    \
    X = upd_w(X, 1, as_v16int16(*(const v8float *)(pa)));                       \
    acc = fpmac(acc, as_v16float(X), 8, 0x76543210, w, 0, 0x76543210)
#ifndef GEMM_FWD_DELAY
#define GEMM_FWD_DELAY 0
#endif
// read 128 bits of B into X (lanes 8i .. 8i+7) / forward them to the next tile
// GEMM_FWD_DELAY: how the 128 bits just read are forwarded. It sets the lag of a tile behind its upstream neighbour,
// and with it how long a cascade beat sits in the cascade register before the neighbour's read takes effect: the
// beat must be gone before the next one is sent 8 cycles later, or the sender stalls (aiesim VCD,
// acc_stream_stall_MCD). Measured on a 4-tile chain, K = 1200, cycles per column:
//    0 (default) from X, right after the read (3 cycles)      : 743   (every sender stalls ~1 cycle per 2 steps)
//    1, 2        from X, 1 / 2 MACs later                     : 783
//   -1           mid / last straight from the stream register : mid -> mid stall-free, but first -> mid stalls
//                (2 cycles), first from X                       3-4 cycles per step: 933
#if GEMM_FWD_DELAY < 0
#define GEMM_RD(i)                                                              \
    if constexpr (POS == GEMM_POS_FIRST) {                                      \
        X = upd_v(X, i, readincr_v8(din));                                      \
    } else {                                                                    \
        const v8int16 vin = readincr_v8(din);                                   \
        if constexpr (POS != GEMM_POS_LAST) { writeincr_v8(dout, vin); }        \
        X = upd_v(X, i, vin);                                                   \
    }
#define GEMM_FW(i)                                                              \
    if constexpr (POS == GEMM_POS_FIRST) { writeincr_v8(dout, ext_v(X, i)); }
#define GEMM_FWD(d, RD, i)                                                      \
    if constexpr ((d) == 0) { if (RD) { GEMM_FW(i); } }
#else
#define GEMM_RD(i) X = upd_v(X, i, readincr_v8(din))
#define GEMM_FW(i)                                                              \
    if constexpr (POS != GEMM_POS_LAST) { writeincr_v8(dout, ext_v(X, i)); }
#define GEMM_FWD(d, RD, i)                                                      \
    if constexpr (GEMM_FWD_DELAY == (d)) { if (RD) { GEMM_FW(i); } }
#endif
// One 16-element step of a column, rotated by hand: the 6 MACs use the B vectors W (wc0, wc1) widened in the
// previous step, and the two stream beats of the NEXT step are read, forwarded and widened in between. chess orders
// every access to X (it is one variable), so the source order below is the schedule: the two reads 4 MACs apart
// (a 128-bit stream read takes 4 cycles), the VSEL last (it overwrites W).
// Lane l of an accumulator sums k = l, l+8, l+16, ... in increasing k (gemm_bf16_ref.h).
#define GEMM_STEP(RD, SEL, EMIT, FIN)                                           \
    {                                                                           \
        const v8float w0 = as_v8float(as_v8int32(ext_w(W, 0)));                 \
        const v8float w1 = as_v8float(as_v8int32(ext_w(W, 1)));                 \
        GEMM_CAS(0, EMIT, FIN);                                                 \
        GEMM_MAC(acc0, pa0, w0);                                                \
        if (RD) { GEMM_RD(0); }                                                 \
        GEMM_FWD(0, RD, 0);                                                     \
        GEMM_CAS(1, EMIT, FIN);                                                 \
        GEMM_MAC(acc1, pa1, w0);                                                \
        GEMM_FWD(1, RD, 0);                                                     \
        GEMM_MAC(acc2, pa2, w0);                                                \
        GEMM_FWD(2, RD, 0);                                                     \
        GEMM_MAC(acc0, pa0 + 8, w1); pa0 += 16;                                 \
        if (RD) { GEMM_RD(1); }                                                 \
        GEMM_FWD(0, RD, 1);                                                     \
        GEMM_CAS(2, EMIT, FIN);                                                 \
        GEMM_MAC(acc1, pa1 + 8, w1); pa1 += 16;                                 \
        GEMM_FWD(1, RD, 1);                                                     \
        GEMM_MAC(acc2, pa2 + 8, w1); pa2 += 16;                                 \
        GEMM_FWD(2, RD, 1);                                                     \
        GEMM_CAS(3, EMIT, FIN);                                                 \
        if (SEL) { W = GEMM_SEL(X); }                                           \
    }

// ---------------------------------------------------------------------------------------------------------------
// Results. They travel on the cascade (384-bit, tile to neighbour), NOT on a second stream: one AIE1 instruction
// moves at most one 32-bit word from the streams and one to the streams (both ports together), so a tile that
// forwards the 600 words of a B column cannot also forward result words on a stream without slowing the column
// down (probe: 128-bit pass-through on two ports = 8 cycles per pair; with n scalars on the second port 4 + n).
//
// Every tile runs ONE uniform loop per column with one cascade beat per step (GEMM_KS beats per column), and no
// cascade access at the column boundary: all tiles of a chain pause at the same place and never wait for each other.
// A beat = the 3 results of one tile (fp32 lanes 0..2). In step 0 a tile sends its own results of the previous
// column, then what it received one step earlier (the first tile: don't-care beats):
//   tile t sends   [r(t), r(t-1), ..., r(0), don't care ...]
// so the last tile receives the results of column j during column j+1, in reverse chain order. It stores every beat
// in a 32-byte slot (pointer going down: slot t = tile t; the don't-care beats land in the head room) and sends the
// GEMM_TILES slots out as 32-bit words during column j+2, 3 words per step in the first GEMM_TILES steps.
#define GEMM_POS_FIRST 0
#define GEMM_POS_MID 1
#define GEMM_POS_LAST 2

// cascade part of a step, split in the send (CW) and the receive (CR) side. Where they sit in the step decides
// when chess issues them relative to the stream accesses, i.e. the phase between the cascade and the data stream
// of two neighbours (GEMM_CW_POS / GEMM_CR_POS: 0 = start of the step, 1 = after the first stream beat,
// 2 = after the second, 3 = end of the step).
#ifndef GEMM_CW_POS
#define GEMM_CW_POS 1
#endif
#ifndef GEMM_CR_POS
#define GEMM_CR_POS 1
#endif
#ifndef GEMM_CAS_MEM
#define GEMM_CAS_MEM 0
#endif
#if GEMM_CAS_MEM            /* the beat in flight is parked in memory (s.cb) between receive and send */
#define GEMM_HELD_GET() (*(const v8float *)&s.cb[0])
#define GEMM_HELD_SET(v) *(v8float *)&s.cb[0] = (v)
#else                       /* ... or stays in a register */
#define GEMM_HELD_GET() held
#define GEMM_HELD_SET(v) held = (v)
#endif
#define GEMM_CW(FIN)                                                            \
    if constexpr (POS != GEMM_POS_LAST) { writeincr(cout, GEMM_HELD_GET()); }
#define GEMM_CR(EMIT)                                                           \
    if constexpr (POS == GEMM_POS_FIRST) {                                      \
        /* a don't-care beat: the running accumulator (a loop-invariant beat would be packed outside the loop, \
           which chess cannot map) */                                           \
        GEMM_HELD_SET(acc0);                                                    \
    } else if constexpr (POS == GEMM_POS_MID) {                                 \
        GEMM_HELD_SET(readincr_v8(cin));                                        \
    } else {                                                                    \
        *pw-- = readincr_v8(cin);                                               \
        if (EMIT) {                                                             \
            writeincr(rout, pr[0]);                                             \
            writeincr(rout, pr[1]);                                             \
            writeincr(rout, pr[2]);                                             \
            pr += 8;                                                            \
        }                                                                       \
    }
#define GEMM_CAS(p, EMIT, FIN)                                                  \
    if constexpr (GEMM_CW_POS == (p)) { GEMM_CW(FIN); }                         \
    if constexpr (GEMM_CR_POS == (p)) { GEMM_CR(EMIT); }

template <int POS>
static inline __attribute__((always_inline)) void gemm_body(gemm_state &s, int32 *const res, const int c,
                                                            input_stream<int16> *din, input_cascade<float> *cin,
                                                            output_stream<int16> *dout, output_cascade<float> *cout,
                                                            output_stream<int32> *rout)
{
    // ---- A: keep the first 3 rows (widened), forward the rest of the chunk
    {
        float *restrict pa = &s.a[0][0];
        for (unsigned i = 0; i < GEMM_RPT * GEMM_KV; i++) chess_prepare_for_pipelining chess_loop_range(8, )
        {
            *(v8float *)pa = widen8(readincr_v8(din));
            pa += 8;
        }
    }
    if constexpr (POS != GEMM_POS_LAST) {
        const unsigned nfw = (GEMM_TILES - 1 - c) * GEMM_RPT * GEMM_KV;
        for (unsigned i = 0; i < nfw; i++) chess_prepare_for_pipelining chess_loop_range(8, )
            writeincr_v8(dout, readincr_v8(din));
    }

    // ---- B columns
    v32int16 GEMM_XST X = null_v32int16();
    v32int16 GEMM_WST W;
    v8float held = null_v8float();                                              // first / mid: the beat to send next
    v8float *restrict pw = (v8float *)(res + GEMM_RES_HEAD + 8 * (c - 1));      // last: where the next beat goes
    const int32 *restrict pr = res + GEMM_RES_HEAD;                             // last: next slot to send

// the first 16 elements of a column: read, forward, widen (the zero lanes of the VSEL come from an A vector)
#define GEMM_PRIME()                                                            \
    GEMM_RD(0);                                                                 \
    GEMM_FW(0);                                                                 \
    GEMM_RD(1);                                                                 \
    GEMM_FW(1);                                                                 \
    X = upd_w(X, 1, as_v16int16(*(const v8float *)&s.a[0][0]));                 \
    W = GEMM_SEL(X);

// One column = GEMM_KS - 1 looped steps + the last step + the boundary: reduce the 8 lanes, keep the results.
// Every step reads and forwards the 16 elements of the NEXT step; the last step of a column does it for the first
// step of the next column (PRIME; the last column of the GEMM has no next), and the VSEL that widens them comes
// after the reduction: W (xc) is free during the reduction, which chess uses for copies of the accumulators.
// The last step and the boundary are straight-line code: chess overlaps the last MACs, the stream accesses and
// the reduction.
// Reduction = ((((((l0+l1)+l2)+l3)+l4)+l5)+l6)+l7 (gemm_bf16_ref.h): 7 fpadds per accumulator into lane 0, the three
// accumulators interleaved. It has the shape of the MACs (acc = acc + x, x = a vector loaded into the upper half of
// X, here the stored copy of the accumulator itself, lane k), which is what chess schedules without spills: one
// fpadd per cycle, 3 cycles between two fpadds of the same accumulator. A tree needs the result of an fpadd as the
// x operand of the next one (6 cycles), i.e. 3 levels = 18 cycles: no better than these 21.
#define GEMM_RED1(acc, r, k)                                                    \
    X = upd_w(X, 1, as_v16int16(*(const v8float *)&s.sv[r][0]));                \
    acc = fpadd(acc, as_v16float(X), 8 + (k), 0x0)
#define GEMM_RED(k) GEMM_RED1(acc0, 0, k); GEMM_RED1(acc1, 1, k); GEMM_RED1(acc2, 2, k)
#define GEMM_COLUMN(PRIME)                                                      \
    {                                                                           \
        const float *restrict pa0 = &s.a[0][0];                                 \
        const float *restrict pa1 = &s.a[1][0];                                 \
        const float *restrict pa2 = &s.a[2][0];                                 \
        v8float GEMM_ST(GEMM_R0) acc0 = null_v8float();                         \
        v8float GEMM_ST(GEMM_R1) acc1 = null_v8float();                         \
        v8float GEMM_ST(GEMM_R2) acc2 = null_v8float();                         \
        if constexpr (POS == GEMM_POS_LAST) {                                   \
            /* the results of column j-2 go out during column j, in the first GEMM_TILES steps */ \
            const unsigned ne = (j >= 2) ? (unsigned)GEMM_TILES : 0u;           \
            for (unsigned i = 0; i < ne; i++) chess_prepare_for_pipelining      \
            {                                                                   \
                GEMM_STEP(true, true, true, false);                                \
            }                                                                   \
            for (unsigned i = ne; i < GEMM_KS - 1; i++) chess_prepare_for_pipelining \
            {                                                                   \
                GEMM_STEP(true, true, false, false);                               \
            }                                                                   \
        } else {                                                                \
            for (unsigned i = 0; i < GEMM_KS - 1; i++) chess_prepare_for_pipelining chess_loop_range(2, ) \
            {                                                                   \
                GEMM_STEP(true, true, false, false);                               \
            }                                                                   \
        }                                                                       \
        /* last step: it reads the first 16 elements of the next column (PRIME) but does not widen them yet */ \
        GEMM_STEP(PRIME, false, false, true);                                         \
        /* reduction: lane 0 of each accumulator takes lanes 1..7 one after the other */ \
        *(v8float *)&s.sv[0][0] = acc0;                                         \
        *(v8float *)&s.sv[1][0] = acc1;                                         \
        *(v8float *)&s.sv[2][0] = acc2;                                         \
        GEMM_RED(1); GEMM_RED(2); GEMM_RED(3);                                  \
        GEMM_RED(4); GEMM_RED(5); GEMM_RED(6); GEMM_RED(7);                     \
        const int32 r0 = ext_elem(as_v8int32(acc0), 0);                         \
        const int32 r1 = ext_elem(as_v8int32(acc1), 0);                         \
        const int32 r2 = ext_elem(as_v8int32(acc2), 0);                         \
        if constexpr (POS == GEMM_POS_LAST) {                                   \
            /* results of column j: buffer (j+1)&1 (the upstream beats arrive during column j+1). */ \
            /* Column j+1 sends buffer j&1 = the results of column j-1. */      \
            int32 *restrict nb = res + ((j + 1) & 1) * GEMM_RES_WORDS + GEMM_RES_HEAD; \
            nb[8 * c + 0] = r0;                                                 \
            nb[8 * c + 1] = r1;                                                 \
            nb[8 * c + 2] = r2;                                                 \
            pw = (v8float *)(nb + 8 * (c - 1));                                 \
            pr = res + (j & 1) * GEMM_RES_WORDS + GEMM_RES_HEAD;                \
        } else {                                                                \
            s.own[0] = r0;                                                      \
            s.own[1] = r1;                                                      \
            s.own[2] = r2;                                                      \
            chess_separator_scheduler();    /* the vector load below reads the 3 words just stored */ \
            GEMM_HELD_SET(as_v8float(*(const v8int32 *)&s.own[0]));             \
        }                                                                       \
        if (PRIME) {                                                            \
            X = upd_w(X, 1, as_v16int16(*(const v8float *)&s.a[0][0]));         \
            W = GEMM_SEL(X);                                                    \
        }                                                                       \
    }

    GEMM_PRIME();
    unsigned j = 0;
    for (; j < GEMM_NB - 1; j++) chess_loop_range(1, )
        GEMM_COLUMN(true);
    GEMM_COLUMN(false);

    // ---- after the last column: its results are still on the cascade
    if constexpr (POS == GEMM_POS_FIRST) {
        writeincr(cout, GEMM_HELD_GET());
        for (unsigned i = 1; i < GEMM_KS; i++) chess_loop_range(1, )
            writeincr(cout, *(const v8float *)&s.a[0][8 * i]);       // don't-care beats
    } else if constexpr (POS == GEMM_POS_MID) {
        for (unsigned i = 0; i < GEMM_KS; i++) chess_loop_range(2, )
        {
            writeincr(cout, GEMM_HELD_GET());
            GEMM_HELD_SET(readincr_v8(cin));
        }
    } else {
        // pr = buffer (NB-1)&1 = column NB-2, complete; pw = buffer NB&1 = column NB-1, upstream beats to come
        for (unsigned i = 0; i < GEMM_TILES; i++) chess_loop_range(2, )
        {
            writeincr(rout, pr[0]);
            writeincr(rout, pr[1]);
            writeincr(rout, pr[2]);
            pr += 8;
        }
        for (unsigned i = 0; i < GEMM_KS; i++) chess_loop_range(2, )
            *pw-- = readincr_v8(cin);
        chess_separator_scheduler();
        pr = res + (GEMM_NB & 1) * GEMM_RES_WORDS + GEMM_RES_HEAD;
        for (unsigned i = 0; i < GEMM_TILES; i++) chess_loop_range(2, )
        {
            writeincr(rout, pr[0]);
            writeincr(rout, pr[1]);
            writeincr(rout, pr[2]);
            pr += 8;
        }
    }
}

void gemm_first::run(input_stream<int16> *din, output_stream<int16> *dout, output_cascade<float> *cout)
{
    gemm_body<GEMM_POS_FIRST>(s, nullptr, 0, din, nullptr, dout, cout, nullptr);
}

void gemm_mid::run(input_stream<int16> *din, input_cascade<float> *cin, output_stream<int16> *dout,
                   output_cascade<float> *cout)
{
    gemm_body<GEMM_POS_MID>(s, nullptr, c, din, cin, dout, cout, nullptr);
}

void gemm_last::run(input_stream<int16> *din, input_cascade<float> *cin, output_stream<int32> *rout)
{
    gemm_body<GEMM_POS_LAST>(s, &res[0], c, din, cin, nullptr, nullptr, rout);
}
