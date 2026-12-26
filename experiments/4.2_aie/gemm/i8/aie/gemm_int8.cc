/*
 * aie_gemm_fp8q kernels (see kernels.h; arithmetic contract in gemm_fmt.h: C = exact int32 sum of int8 products).
 *
 * The int8 MAC of AIE1 (mac16 with a v128int8 x buffer and a v32int8 z buffer; measured with the tools, see
 * opendpu: gemm_coord/NOTE_int_mac.md): 16 acc48 lanes x 8 products. The selection is 16-bit granular in x:
 * lanes 2q and 2q+1 take the low and the high byte of the same 16-bit items, so with A stored row-major the two lanes
 * of a pair are the even and the odd columns of ONE row, 16 consecutive columns per instruction:
 *     lane 2q   : sum over m = 0..3 of x[P + 4m + 0] * z[4m + 0] + x[P + 4m + 2] * z[4m + 2]
 *     lane 2q+1 : sum over m = 0..3 of x[P + 4m + 1] * z[4m + 1] + x[P + 4m + 3] * z[4m + 3]
 * (xstep 4, default xsquare; zstep 4, zoffsets 0 for even / 2 for odd lanes, zsquare 0x3120), P = start of the row's
 * 16 bytes in x. 6 lane pairs = the 6 rows of the tile: ONE MAC per 16 columns = 96 products, x = 96 bytes = three
 * 256-bit loads of the block layout of kernels.h, z = one 128-bit stream word of the B column.
 *     x offsets (4 bytes per unit; an odd pair is relative to the even pair before it, + 1):
 *     pair 0 -> row 0 (byte 0), 1 -> row 1 (16), 2 -> row 2 (32), 3 -> row 4 (64), 4 -> row 3 (48), 5 -> row 5 (80)
 * At the end of a column the 12 lanes go to int32 (lsrs), one add16 adds the lane pairs and puts the rows in order.
 *
 * Results travel on the cascade (the stream-out slot of a tile is taken by the B forward: one 32-bit word in and one
 * out per cycle, NOTE_bf16_stream_budget.md). One loop iteration = 3 steps of 16 columns = 12 stream words and
 * 2 cascade beats, the same in every tile, so neighbours never wait on a position-dependent phase. A beat = the 6
 * results of one tile; per column a tile first sends its own results of the previous column, then relays what it
 * received. Tile c keeps the LAST 6 rows it receives (row block NT-1-c of the chain), so the last tile holds rows
 * 0..5 and receives the other blocks in ascending order: 2 beats = 12 results = three 128-bit result words per
 * iteration go straight to the result stream, without a buffer.
 */
#include <adf.h>
#include "kernels.h"

#define GQ_POS_FIRST 0
#define GQ_POS_MID 1
#define GQ_POS_LAST 2
/* merge of an even-block tile's own beat (lanes 0..5) with its upstream's beat (lanes 8..13 of the concat):
   lanes 0..7 = own0..5 up0 up1, lanes 8..11 = up2..up5 */
#define GQ_MRG_LO 0x98543210u
#define GQ_MRG_HI 0x0000dcbau

#ifndef GQ_XST
#define GQ_XST
#endif
#ifndef GQ_ZST
#define GQ_ZST
#endif

/* one step: 16 columns of B in (and on to the next tile), 96 products */
#define GQ_STEP()                                                               \
    {                                                                           \
        const v4int32 w = readincr_v4(din);                                     \
        if constexpr (POS != GQ_POS_LAST) { writeincr_v4(dout, w); }            \
        Z = upd_v(Z, 0, as_v16int8(w));                                         \
        X = upd_w(X, 0, *(const v32int8 *)(pa));                                \
        X = upd_w(X, 1, *(const v32int8 *)(pa + 32));                           \
        X = upd_w(X, 2, *(const v32int8 *)(pa + 64));                           \
        pa += 96;                                                               \
        acc = mac16(acc, X, 0, 0x007c7830, 4, 0x3210, Z, 0, 0x10101010, 4, 0x3120); \
    }

/* cascade beats of one iteration (v8int32 on the acc48 cascade).
   mid:   send the held beat, take the next one.
   first: its own results in the first beat of a column (OWN), don't-care beats otherwise. The don't-care beat is the
          B word just read, NOT a constant: that makes the cascade write wait for the stream word of its step, i.e.
          puts it where the mid tile has it. (With free beats chess sent both at the start of the iteration: the next
          tile reads them 3 and 11 cycles into its own iteration, the cascade filled up and the first tile stalled
          ~17 cycles per iteration: aiesim, VCD acc_stream_stall_MCD.)
   last:  beat A completes a pair with the carried one (12 results -> lanes 0..11 of Q), beat B is carried. */
#define GQ_BEAT_A(OWN)                                                          \
    if constexpr (POS == GQ_POS_FIRST) {                                        \
        if (OWN) { writeincr(cout, held); }                             \
        else { writeincr(cout, as_v8int32(Z)); }                        \
    } else if constexpr (POS == GQ_POS_MID) {                                   \
        if (OWN) {                                                              \
            const v8int32 t = readincr_v8(cin);                            \
            const v16int32 m = shuffle16(concat(held, t), 0, mlo, mhi);         \
            writeincr(cout, ext_w(m, 0));                               \
            held = ext_w(m, 1);                                                 \
        } else {                                                                \
            writeincr(cout, held);                                      \
            held = readincr_v8(cin);                                       \
        }                                                                       \
    } else {                                                                    \
        const v8int32 f = readincr_v8(cin);                                \
        if (OWN) { Q = shuffle16(concat(carry, f), 0, GQ_MRG_LO, GQ_MRG_HI); }  \
        else { Q = concat(carry, f); }                                          \
    }
#define GQ_BEAT_B()                                                             \
    if constexpr (POS == GQ_POS_FIRST) {                                        \
        writeincr(cout, as_v8int32(Z));                                 \
    } else if constexpr (POS == GQ_POS_MID) {                                   \
        writeincr(cout, held);                                          \
        held = readincr_v8(cin);                                           \
    } else {                                                                    \
        carry = readincr_v8(cin);                                          \
    }
#define GQ_EMIT()                                                               \
    {                                                                           \
        writeincr_v4(rout, ext_v(Q, 0));                                        \
        writeincr_v4(rout, ext_v(Q, 1));                                        \
        writeincr_v4(rout, ext_v(Q, 2));                                        \
    }

/* OWN: first iteration of a column after the first one (the tile's results of the previous column are due) */
#define GQ_ITER(EMIT, OWN)                                                      \
    {                                                                           \
        GQ_STEP();                                                              \
        GQ_BEAT_A(OWN);                                                         \
        GQ_STEP();                                                              \
        GQ_BEAT_B();                                                            \
        GQ_STEP();                                                              \
        if constexpr (POS == GQ_POS_LAST) { if (EMIT) GQ_EMIT(); }              \
    }

/* 12 acc lanes -> 6 results in row order (lanes 0..5) = this tile's beat for the next column; restart the column */
#define GQ_REDUCE()                                                             \
    {                                                                           \
        const v16int32 l = lsrs(acc, 0);                                        \
        const v16int32 r = add16(l, 0, 0x00a68420, 0x00000000, 0, 0x00b79531, 0x00000000); \
        if constexpr (POS == GQ_POS_LAST) {                                     \
            carry = ext_w(r, 0);                                                \
        } else {                                                                \
            held = ext_w(r, 0);                                                 \
        }                                                                       \
        pa = &s.a[0];                                                           \
        acc = null_v16acc48();                                                  \
    }

/* iterations 1 .. GQ_SUPER-2 of a column. EMIT: the last tile sends the results of the previous column, pair i in
   iteration i < NT/2 (the full design: every iteration) */
#define GQ_LOOPS(EMIT)                                                          \
    if constexpr (POS == GQ_POS_LAST && (EMIT)) {                               \
        for (unsigned i = 1; i < GQ_NE_LOOP; i++) chess_prepare_for_pipelining chess_loop_range(1, ) \
            GQ_ITER(true, false);                                                    \
        if constexpr (GQ_NE_LOOP < GQ_SUPER - 1) {                              \
            for (unsigned i = GQ_NE_LOOP; i < GQ_SUPER - 1; i++) chess_prepare_for_pipelining chess_loop_range(1, ) \
                GQ_ITER(false, false);                                               \
        }                                                                       \
    } else {                                                                    \
        for (unsigned i = 1; i < GQ_SUPER - 1; i++) chess_prepare_for_pipelining chess_loop_range(1, ) \
            GQ_ITER(false, false);                                                   \
    }
/* emitting iterations among 1 .. GQ_SUPER-2, and whether the last iteration of a column emits */
#define GQ_NE_LOOP ((GEMM_NT / 2) < (GQ_SUPER - 1) ? (GEMM_NT / 2) : (GQ_SUPER - 1))
#define GQ_EMIT_LAST ((GEMM_NT / 2) == GQ_SUPER)

/* column boundary = straight-line code: the last iteration of a column, the reduction and the first iteration of the
   next column, so that chess overlaps the reduction and the loop set-up with the 24 stream words of the two
   iterations (a separate boundary block cost 28 instructions without any stream access). */
#define GQ_BOUNDARY(EMIT_LAST, EMIT_FIRST)                                      \
    {                                                                           \
        GQ_ITER(EMIT_LAST, false);                                              \
        GQ_REDUCE();                                                            \
        GQ_ITER(EMIT_FIRST, true);                                              \
    }

template <int POS>
static inline __attribute__((always_inline)) void gq_body(gq_state &s, const int c, input_stream_int32 *din,
                                                          input_cascade<int32> *cin, output_stream_int32 *dout,
                                                          output_cascade<int32> *cout, output_stream_int32 *rout)
{
    /* ---- A: forward the rows of the tiles downstream, keep the last 6 (block layout) */
    if constexpr (POS != GQ_POS_LAST) {
        const unsigned nfw = (unsigned)(GEMM_NT - 1 - c) * GEMM_RPT * GQ_BLKS;
        for (unsigned i = 0; i < nfw; i++) chess_prepare_for_pipelining chess_loop_range(GEMM_RPT * GQ_BLKS, )
            writeincr_v4(dout, readincr_v4(din));
    }
    for (unsigned r = 0; r < GEMM_RPT; r++) {
        int8 *restrict p = &s.a[16 * r];
        for (unsigned i = 0; i < GQ_BLKS; i++) chess_prepare_for_pipelining chess_loop_range(3, )
        {
            *(v16int8 *)p = as_v16int8(readincr_v4(din));
            p += 96;
        }
    }

    /* ---- B columns */
    v128int8 GQ_XST X = undef_v128int8();
    v32int8 GQ_ZST Z = undef_v32int8();
    v8int32 held = null_v8int32();          /* first / mid: the beat to send next */
    /* beat format (i8opt v2, v5): a tile whose row block NT-1-c is even ("pair head") merges, at the column boundary, its
       own 6 results with the first 2 of the beat it just received from its upstream neighbour (odd row block), and
       sends the other 4 of that beat in the next slot: [own0..5 up0 up1] [up2..up5 x x x x]. Every beat pair that
       reaches the last tile is then three 128-bit result words as they stand (lo, hi of the first, lo of the
       second): the last tile emits without a shuffle (the shuffle + register spill made its emitting loop 16
       instructions per 12 cycles = 400 cycles per column for NT = 50). Odd-block tiles pass their own beat as is
       (identity offsets). Runtime offsets: one code for all positions. */
    const unsigned mlo = ((GEMM_NT - 1 - c) & 1) ? 0x76543210u : GQ_MRG_LO;
    const unsigned mhi = ((GEMM_NT - 1 - c) & 1) ? 0xfedcba98u : GQ_MRG_HI;
    v8int32 carry = null_v8int32();         /* last: the first beat of the next pair */
    v16int32 Q = null_v16int32();

    const int8 *restrict pa = &s.a[0];
    v16acc48 acc = null_v16acc48();

    GQ_ITER(false, false);                                   /* column 0: nothing to send yet */
    GQ_LOOPS(false);
    GQ_BOUNDARY(false, true);
    for (unsigned j = 1; j < GQ_NC - 1; j++) chess_loop_range(1, )
    {
        GQ_LOOPS(true);
        GQ_BOUNDARY(GQ_EMIT_LAST, true);
    }
    GQ_LOOPS(true);                                     /* last column */
    GQ_ITER(GQ_EMIT_LAST, false);
    GQ_REDUCE();

    /* ---- the results of the last column are still on the cascade */
    if constexpr (POS == GQ_POS_FIRST) {
        for (unsigned i = 0; i < GQ_BEATS; i++) chess_loop_range(2, )
            writeincr(cout, held);
    } else if constexpr (POS == GQ_POS_MID) {
        {
            const v8int32 t = readincr_v8(cin);
            const v16int32 m = shuffle16(concat(held, t), 0, mlo, mhi);
            writeincr(cout, ext_w(m, 0));
            held = ext_w(m, 1);
        }
        for (unsigned i = 1; i < GQ_BEATS; i++) chess_loop_range(2, )
        {
            writeincr(cout, held);
            held = readincr_v8(cin);
        }
    } else {
        {
            const v8int32 f = readincr_v8(cin);
            Q = shuffle16(concat(carry, f), 0, GQ_MRG_LO, GQ_MRG_HI);
            carry = readincr_v8(cin);
            GQ_EMIT();
        }
        for (unsigned i = 1; i < GQ_SUPER; i++) chess_loop_range(1, )
        {
            const v8int32 f = readincr_v8(cin);
            Q = concat(carry, f);
            carry = readincr_v8(cin);
            if (i < GEMM_NT / 2) GQ_EMIT();
        }
    }
}

void GemmQFirst::run(input_stream_int32 *din, output_stream_int32 *dout, output_cascade<int32> *cout)
{
    gq_body<GQ_POS_FIRST>(s, c, din, nullptr, dout, cout, nullptr);
}

void GemmQMid::run(input_stream_int32 *din, input_cascade<int32> *cin, output_stream_int32 *dout,
                   output_cascade<int32> *cout)
{
    gq_body<GQ_POS_MID>(s, c, din, cin, dout, cout, nullptr);
}

void GemmQLast::run(input_stream_int32 *din, input_cascade<int32> *cin, output_stream_int32 *rout)
{
    gq_body<GQ_POS_LAST>(s, c, din, cin, nullptr, nullptr, rout);
}
