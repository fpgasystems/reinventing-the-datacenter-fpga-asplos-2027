/*
 * aie_gemm_fp8: one tile of the fp8 GEMM chain (AIE1, xcvc1902).
 *
 * Stream protocol (SPEC.md, as seen by the PL): the chain receives its A chunk as fp8 bytes, then B^T column by
 * column, and returns per column the 150 results of the chain in row order. Inside the chain (AIE-only choices, see
 * "Result words" below) tile c forwards the rows of the downstream tiles and keeps the last 3 it receives (decoded
 * once to fp32); for every column of B it forwards the 1200 fp8 bytes and computes its 3 dot products in fp32.
 *
 * The tile has ONE vector operation per cycle, so a column costs (decode ops + fp MACs) cycles, and it has only
 * 8 256-bit registers, so decode and MAC run as separate loops over tile memory:
 *     MAC loop of column j     450 fp MACs (150 chunks x 3 rows), and in its move / store slots the stream read +
 *                              forward of column j+1 into raw_ (75 x 128 bit)
 *     decode loop              raw_ -> fb_ (fp8_decode.h), then the results of column j go out
 * The decode (fp8_decode.h) is the only format dependent code. It delivers B * 2^-FP8_GB; A is stored as
 * A * 2^+FP8_GB, so every product and every sum is exactly the unscaled fp32 value (see fp8_decode.h).
 */
#include <adf.h>
#include "gemm_fp8_cfg.h"
#include "kernels.h"
#include "fp8_decode.h"

#define FP_ID 0x76543210u

alignas(32) static const float fp8_scale[8] = { FP8_SCALE, FP8_SCALE, FP8_SCALE, FP8_SCALE,
                                                FP8_SCALE, FP8_SCALE, FP8_SCALE, FP8_SCALE };

/* horizontal sum in the order of gemm_fp8_ref.h; returns the fp32 bit pattern */
static inline __attribute__((always_inline)) int hsum(v8float t)
{
    v8float s = fpadd(t, t, 0, 0x32107654u);
    v8float u = fpadd(s, s, 0, 0x10321032u);
    v8float v = fpadd(u, u, 0, 0x01010101u);
    return ext_elem(as_v8int32(v), 0);
}

/* K bytes from the stream into raw (and downstream) */
template <bool FWD>
static inline __attribute__((always_inline)) void rd_col(input_stream_int32 *din, output_stream_int32 *dout,
                                                         unsigned char *restrict raw)
{
    v4int32 *restrict rp = (v4int32 *)raw;
    for (int i = 0; i < GEMM_K / 16; i++)
        chess_prepare_for_pipelining chess_loop_range(2, )
    {
        const v4int32 w = readincr_v4(din);
        if (FWD) writeincr_v4(dout, w);
        *rp++ = w;
    }
}

/* the 3 dot products of one column: fb x A; with RD the next column is read (and forwarded) meanwhile */
template <bool RD, bool FWD>
static inline __attribute__((always_inline)) void mac_col(const float *restrict A0, const float *restrict A1,
                                                          const float *restrict A2, const float *restrict fb,
                                                          input_stream_int32 *din, output_stream_int32 *dout,
                                                          unsigned char *restrict raw, output_stream_int32 *rout_own,
                                                          v8float (&res)[GEMM_RPT])
{
    v8float acc[GEMM_RPT][GEMM_NACC];
    for (int r = 0; r < GEMM_RPT; r++)
        for (int q = 0; q < GEMM_NACC; q++) acc[r][q] = null_v8float();

    const v8float *restrict a0 = (const v8float *)A0;
    const v8float *restrict a1 = (const v8float *)A1;
    const v8float *restrict a2 = (const v8float *)A2;
    const v16float *restrict bp = (const v16float *)fb;
    v4int32 *restrict rp = (v4int32 *)raw;

    v16float b = *bp++;                 /* 2 chunks of B: lanes 0..7 and 8..15 of one 512-bit register */
    for (int i = 0; i < GEMM_K / 16; i++)
        chess_prepare_for_pipelining chess_loop_range(2, )
    {
        if (RD) {
            const v4int32 w = readincr_v4(din);
            if (FWD) writeincr_v4(dout, w);
            *rp++ = w;
        }
        acc[0][0] = fpmac(acc[0][0], b, 0, FP_ID, *a0++, 0, FP_ID);
        acc[1][0] = fpmac(acc[1][0], b, 0, FP_ID, *a1++, 0, FP_ID);
        acc[2][0] = fpmac(acc[2][0], b, 0, FP_ID, *a2++, 0, FP_ID);
        const v16float bn = *bp++;      /* next step's B, loaded while the upper half of b is still in use */
        acc[0][1 % GEMM_NACC] = fpmac(acc[0][1 % GEMM_NACC], b, 8, FP_ID, *a0++, 0, FP_ID);
        acc[1][1 % GEMM_NACC] = fpmac(acc[1][1 % GEMM_NACC], b, 8, FP_ID, *a1++, 0, FP_ID);
        acc[2][1 % GEMM_NACC] = fpmac(acc[2][1 % GEMM_NACC], b, 8, FP_ID, *a2++, 0, FP_ID);
        b = bn;
    }
    for (int r = 0; r < GEMM_RPT; r++) {
        v8float t = acc[r][0];
        for (int q = 1; q < GEMM_NACC; q++) t = fpadd(t, acc[r][q]);
        res[r] = t;
    }
}

/*
 * Result words. Between the tiles a column of results travels as 128-bit words, one per tile: [r0, r1, r2, 0].
 * Per column every tile writes its OWN word first and then passes NT-1 words of its upstream tiles, the same
 * operations at the same place in every tile: the first tile passes zeros, the word of the tile 50 hops upstream
 * does not exist and one junk word is read and dropped. (Uniform on purpose. A tile-dependent pause, e.g. "forward 3c
 * words, then add mine", delays every tile downstream of it, and the delays add up along the chain: aiesim +17 to
 * +60 cycles per tile per column for the variants tried.) Since the own word leads, tile c holds the LAST 3 rows of
 * what it receives, i.e. chunk rows 3(NT-1-c) .. +2, and the last tile emits the rows in ascending order, 3 words per
 * tile, as the SPEC output stream. The words of column j pass during the DECODE of column j+1, whose loop uses no
 * stream: one 128-bit word per 32-element step.
 */
#define GEMM_NPASS (GEMM_NT - 1)              /* upstream result words (128 bit) passed per column */
/* one word per decode step: two per step fill 8 of the 9 stream cycles of a step and every 128-bit write then waits
   for the one before (measured on the card: ~380 stall cycles per column and tile with two per step). The words
   that do not fit (NT-1 > KP/32 steps) pass in a plain loop behind the decode, 4 cycles each. */
#define GEMM_NPASS_DEC ((GEMM_NPASS) < (GEMM_KP / 32) ? (GEMM_NPASS) : (GEMM_KP / 32))

/* KIND: 0 first tile (sources zeros), 1 middle (128-bit pass), 2 last (128 bit in, 3 words out) */
template <int KIND>
static inline __attribute__((always_inline)) void res_pass1(input_stream_int32 *rin, output_stream_int32 *rout)
{
    if (KIND == 0) {
        writeincr_v4(rout, null_v4int32());
    } else if (KIND == 1) {
        writeincr_v4(rout, readincr_v4(rin));
    } else {
        const v4int32 q = readincr_v4(rin);
        writeincr(rout, ext_elem(q, 0));
        writeincr(rout, ext_elem(q, 1));
        writeincr(rout, ext_elem(q, 2));
    }
}
template <int KIND> struct res_pass {
    input_stream_int32 *rin; output_stream_int32 *rout;
    inline __attribute__((always_inline)) void operator()(int) const { res_pass1<KIND>(rin, rout); }
};
template <int KIND>
static inline __attribute__((always_inline)) void res_own(output_stream_int32 *rout, const int *own)
{
    if (KIND == 2) {
        writeincr(rout, own[0]);
        writeincr(rout, own[1]);
        writeincr(rout, own[2]);
    } else {
        v4int32 q = null_v4int32();
        q = upd_elem(q, 0, own[0]);
        q = upd_elem(q, 1, own[1]);
        q = upd_elem(q, 2, own[2]);
        writeincr_v4(rout, q);
    }
}
/* the upstream words [i0, NT-1) in a plain loop, then drop the junk word behind the last upstream word */
template <int KIND>
static inline __attribute__((always_inline)) void res_tail(input_stream_int32 *rin, output_stream_int32 *rout, int i0)
{
    for (int i = i0; i < GEMM_NPASS; i++) res_pass1<KIND>(rin, rout);
    if (KIND != 0) (void)readincr_v4(rin);
}

template <bool HAS_RIN, bool HAS_DOUT>
static inline __attribute__((always_inline)) void gemm_tile(float *restrict A0, float *restrict A1,
                                                            float *restrict A2, float *restrict fb,
                                                            unsigned char *restrict raw, unsigned char *restrict c8,
                                                            const int c, input_stream_int32 *din,
                                                            input_stream_int32 *rin, output_stream_int32 *dout,
                                                            output_stream_int32 *rout)
{
    const fp8_consts k = fp8_load_consts();

    /* ---- 1. A: forward the rows of the downstream tiles, then this tile's 3 rows (the last ones it receives):
     *      decoded, scaled by 2^(2*FP8_GB) in two exact steps ---- */
    if (HAS_DOUT) {
        const int nfwd = (GEMM_NT - 1 - c) * (GEMM_RPT * GEMM_K / 16);
        for (int i = 0; i < nfwd; i++)
            chess_prepare_for_pipelining
        {
            writeincr_v4(dout, readincr_v4(din));
        }
    }
    {
        const v8float sc = *(const v8float *)fp8_scale;
        for (int row = 0; row < GEMM_RPT; row++) {
            v8float *restrict ap = (v8float *)(row == 0 ? A0 : row == 1 ? A1 : A2);
            rd_col<false>(din, dout, raw);
            fp8_decode_buf(raw, c8, fb, GEMM_KP, k);
            const v8float *restrict bp = (const v8float *)fb;
            for (int i = 0; i < GEMM_K / 8; i++)
                chess_prepare_for_pipelining chess_loop_range(2, )
            {
                const v8float t = fpmul(*bp++, 0, FP_ID, sc, 0, FP_ID);
                *ap++ = fpmul(t, 0, FP_ID, sc, 0, FP_ID);
            }
        }
    }

    /* ---- 2. B^T: the result words of column j pass during the decode of column j+1, the last ones afterwards ---- */
    const int nstep = GEMM_KP / 32;
    const int ndec = GEMM_NPASS_DEC;
    const res_pass<(!HAS_RIN ? 0 : (HAS_DOUT ? 1 : 2))> pass = { rin, rout };
    int own[GEMM_RPT] = { 0, 0, 0 };
    rd_col<HAS_DOUT>(din, dout, raw);
    for (int j = 0; j < GEMM_N; j++) {
        v8float res[GEMM_RPT];
        fp8_strip_buf(raw, c8, GEMM_KP);
        if (j > 0 && GEMM_NT > 1) {
            res_own<(!HAS_RIN ? 0 : (HAS_DOUT ? 1 : 2))>(rout, own);
            if (ndec > 0) fp8_widen_buf(raw, c8, fb, 0, ndec, k, pass);
            if (ndec < nstep) fp8_widen_buf(raw, c8, fb, ndec, nstep, k, fp8_no_side());
            res_tail<(!HAS_RIN ? 0 : (HAS_DOUT ? 1 : 2))>(rin, rout, ndec);
        } else {
            fp8_widen_buf(raw, c8, fb, 0, nstep, k, fp8_no_side());
        }
        if (j < GEMM_N - 1) mac_col<true, HAS_DOUT>(A0, A1, A2, fb, din, dout, raw, rout, res);
        else                mac_col<false, false>(A0, A1, A2, fb, din, dout, raw, rout, res);
        for (int r = 0; r < GEMM_RPT; r++) own[r] = hsum(res[r]);
        if (GEMM_NT == 1)
            for (int r = 0; r < GEMM_RPT; r++) writeincr(rout, own[r]);
    }
    if (GEMM_NT > 1) {
        res_own<(!HAS_RIN ? 0 : (HAS_DOUT ? 1 : 2))>(rout, own);
        res_tail<(!HAS_RIN ? 0 : (HAS_DOUT ? 1 : 2))>(rin, rout, 0);
    }
}

void GemmFp8First::run(input_stream_int32 *din, output_stream_int32 *dout, output_stream_int32 *rout)
{
    gemm_tile<false, true>(A0_, A1_, A2_, fb_, raw_, lo2b_, c_, din, nullptr, dout, rout);
}

void GemmFp8Mid::run(input_stream_int32 *din, input_stream_int32 *rin, output_stream_int32 *dout,
                     output_stream_int32 *rout)
{
    gemm_tile<true, true>(A0_, A1_, A2_, fb_, raw_, lo2b_, c_, din, rin, dout, rout);
}

void GemmFp8Last::run(input_stream_int32 *din, input_stream_int32 *rin, output_stream_int32 *rout)
{
    gemm_tile<true, false>(A0_, A1_, A2_, fb_, raw_, lo2b_, c_, din, rin, nullptr, rout);
}

void GemmFp8Solo::run(input_stream_int32 *din, output_stream_int32 *rout)
{
    gemm_tile<false, false>(A0_, A1_, A2_, fb_, raw_, lo2b_, c_, din, nullptr, nullptr, rout);
}
