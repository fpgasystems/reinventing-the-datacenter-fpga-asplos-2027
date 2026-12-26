/*
 * aie_gemm_{i32,bf16,fp8}: the stream protocol of one chain, shared by the ARM harness (gemm_harness.h), the x86sim /
 * aiesim file tool (gemm_simfiles.h) and the HLS test benches. Format agnostic: the format header (gemm_fmt.h of the
 * app's AIE directory) is included BEFORE this file and provides
 *
 *   GEMM_FMT_NAME           "i32" | "bf16" | "fp8"
 *   gemm_elem_t             element type of A and B as stored in DDR / sent on the stream (int32_t, uint16_t, uint8_t)
 *   gemm_res_t              result type, always 4 bytes (int32_t or float)
 *   void   gemm_fmt_gen(gemm_elem_t *A, gemm_elem_t *B, int M, int K, int N, uint32_t seed)   row-major A[M][K], B[K][N]
 *   gemm_res_t gemm_fmt_dot(const gemm_elem_t *a, const gemm_elem_t *b, int K)   one C element, in the AIE kernel's
 *                           exact arithmetic (lanes, reduction order, fused or not), a = a row of A, b = a column of B
 *   int    gemm_fmt_same(gemm_res_t got, gemm_res_t ref)     1 = accepted (bit-exact, or the format's tolerance)
 *   double gemm_fmt_err(gemm_res_t got, gemm_res_t ref)      |difference| (absolute or relative) for the report
 *   GEMM_FMT_PEAK_NOTE      text for the "% of peak" line
 *
 * Geometry (SPEC.md): M x K times K x N, NCH chains of NT tiles, RPT rows of A per tile, M = NCH * NT * RPT.
 * The reduced sims override NT / N / NCH with -D (K stays 1200: it sets the per-column cost).
 */
#ifndef GEMM_LAYOUT_H
#define GEMM_LAYOUT_H

#include <cstdint>
#include <cstddef>
#include <cstring>

#ifndef GEMM_NCH
#define GEMM_NCH 8            /* chains = AIE rows = PLIO pairs */
#endif
#ifndef GEMM_NT
#define GEMM_NT 50            /* tiles per chain */
#endif
#ifndef GEMM_RPT
#define GEMM_RPT 3            /* rows of A per tile */
#endif
#ifndef GEMM_K
#define GEMM_K 1200
#endif
#ifndef GEMM_N
#define GEMM_N 1200           /* columns of B */
#endif
#ifndef GEMM_NCG
#define GEMM_NCG 1            /* column groups: chain r holds row block r % NRB and computes the columns of group r / NRB
                                 (1 = every chain sees all of B, the i32 / bf16 / fp8 geometry) */
#endif
#define GEMM_ROWS_PER_CHAIN (GEMM_NT * GEMM_RPT)
#define GEMM_NRB (GEMM_NCH / GEMM_NCG)                 /* row blocks */
#define GEMM_NC  (GEMM_N / GEMM_NCG)                   /* columns of B per chain */
#define GEMM_M (GEMM_NRB * GEMM_ROWS_PER_CHAIN)
static inline int gemm_chain_of(size_t row, size_t col) { return (int)(col / GEMM_NC) * GEMM_NRB + (int)(row / GEMM_ROWS_PER_CHAIN); }

#define GEMM_BEAT_BYTES  64u      /* one 512-bit DDR beat */
#define GEMM_BURST_BYTES 4096u    /* async_{rd,wr}_stream FIXED_LEN = 64 beats */
#define GEMM_WORD_BYTES  16u      /* one 128-bit PLIO word */

/* bytes of one chain's input stream (A chunk, then B^T) and output stream (4-byte results, column-major) */
static inline size_t gemm_in_bytes(void)  { return ((size_t)GEMM_ROWS_PER_CHAIN * GEMM_K + (size_t)GEMM_NC * GEMM_K) * sizeof(gemm_elem_t); }
static inline size_t gemm_out_bytes(void) { return (size_t)GEMM_ROWS_PER_CHAIN * GEMM_NC * 4; }
/* the same in 128-bit PLIO words (both are whole numbers of words for the SPEC geometry; checked by the users) and in
   4 KB DDR bursts (the last burst is padded: gemm_io drops the padding on the way in and adds it on the way out) */
static inline uint32_t gemm_in_words(void)   { return (uint32_t)(gemm_in_bytes() / GEMM_WORD_BYTES); }
static inline uint32_t gemm_out_words(void)  { return (uint32_t)(gemm_out_bytes() / GEMM_WORD_BYTES); }
static inline uint32_t gemm_in_bursts(void)  { return (uint32_t)((gemm_in_bytes() + GEMM_BURST_BYTES - 1) / GEMM_BURST_BYTES); }
static inline uint32_t gemm_out_bursts(void) { return (uint32_t)((gemm_out_bytes() + GEMM_BURST_BYTES - 1) / GEMM_BURST_BYTES); }
static inline int gemm_layout_ok(void) { return gemm_in_bytes() % GEMM_WORD_BYTES == 0 && gemm_out_bytes() % GEMM_WORD_BYTES == 0; }

/* B (row-major K x N) -> B^T (N columns of K elements, contiguous): what every chain streams after its A chunk */
static inline void gemm_transpose_b(const gemm_elem_t *B, gemm_elem_t *Bt) {
    for (int k = 0; k < GEMM_K; k++)
        for (int j = 0; j < GEMM_N; j++) Bt[(size_t)j * GEMM_K + k] = B[(size_t)k * GEMM_N + j];
}
/* chain r's input stream into dst (gemm_in_bytes() bytes; the caller zeroes the burst padding behind it) */
static inline void gemm_build_chain_input(int r, const gemm_elem_t *A, const gemm_elem_t *Bt, void *dst) {
    const size_t a_bytes = (size_t)GEMM_ROWS_PER_CHAIN * GEMM_K * sizeof(gemm_elem_t);
    memcpy(dst, A + (size_t)(r % GEMM_NRB) * GEMM_ROWS_PER_CHAIN * GEMM_K, a_bytes);
    memcpy((char *)dst + a_bytes, Bt + (size_t)(r / GEMM_NRB) * GEMM_NC * GEMM_K, (size_t)GEMM_NC * GEMM_K * sizeof(gemm_elem_t));
}
/* chain r's output stream (for j in its column group: for i: C[rb * ROWS + i][cg * NC + j]) into row-major C[M][N] */
static inline void gemm_unscramble(int r, const void *out, gemm_res_t *C) {
    const gemm_res_t *o = (const gemm_res_t *)out;
    const int rb = r % GEMM_NRB, cg = r / GEMM_NRB;
    for (int j = 0; j < GEMM_NC; j++)
        for (int i = 0; i < GEMM_ROWS_PER_CHAIN; i++)
            C[(size_t)(rb * GEMM_ROWS_PER_CHAIN + i) * GEMM_N + cg * GEMM_NC + j] = o[(size_t)j * GEMM_ROWS_PER_CHAIN + i];
}
/* reference rows [row0, row1) of C from A and B^T through the format's dot product */
static inline void gemm_ref_rows(const gemm_elem_t *A, const gemm_elem_t *Bt, gemm_res_t *C, int row0, int row1) {
    for (int i = row0; i < row1; i++)
        for (int j = 0; j < GEMM_N; j++)
            C[(size_t)i * GEMM_N + j] = gemm_fmt_dot(A + (size_t)i * GEMM_K, Bt + (size_t)j * GEMM_K, GEMM_K);
}

#endif /* GEMM_LAYOUT_H */
