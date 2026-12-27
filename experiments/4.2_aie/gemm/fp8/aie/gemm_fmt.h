/*
 * aie_gemm_fp8: the format header of the shared GEMM harness (API in arm/gemm_common/gemm_layout.h). It only adapts
 * gemm_fp8_ref.h, the ONE place the fp8 format and arithmetic are defined (also used by the x86sim / aiesim golden).
 *
 * fp8 = OCP E4M3 (default) or E5M2 (-DFP8_E5M2), one byte per element, widened exactly to fp32; products and
 * accumulation in fp32 in the kernel's lane / reduction order; the compare is BIT-EXACT.
 */
#ifndef GEMM_FMT_H
#define GEMM_FMT_H

#include <cstdint>
#include <cmath>
#include <cstring>
#include "gemm_fp8_ref.h"

#define GEMM_FMT_NAME "fp8"
#define GEMM_FMT_PEAK_NOTE "400 tiles x 8 fp32 MAC/cycle x 1.25 GHz (fp8 " FP8_NAME " decoded to fp32 on the tile)"
typedef uint8_t gemm_elem_t;
typedef float gemm_res_t;

/* row-major A[M][K], B[K][N]: random finite codes; every finite code (zeros, subnormals) occurs in A and in B */
static inline void gemm_fmt_gen(gemm_elem_t *A, gemm_elem_t *B, int M, int K, int N, uint32_t seed) {
    fp8_gen(A, (size_t)M * K, 2 * seed + 1);
    fp8_gen(B, (size_t)K * N, 2 * seed + 2);
}
/* one C element: a = row of A, b = column of B (K contiguous elements) */
static inline gemm_res_t gemm_fmt_dot(const gemm_elem_t *a, const gemm_elem_t *b, int K) {
    const float *t = fp8_table();
    float af[K], bf[K];
    for (int k = 0; k < K; k++) { af[k] = t[a[k]]; bf[k] = t[b[k]]; }
    return fp8_dot_f32(af, bf, K);
}
static inline int gemm_fmt_same(gemm_res_t got, gemm_res_t ref) {
    uint32_t g, r;
    memcpy(&g, &got, 4);
    memcpy(&r, &ref, 4);
    return g == r;
}
static inline double gemm_fmt_err(gemm_res_t got, gemm_res_t ref) { return std::fabs((double)got - (double)ref); }

#endif /* GEMM_FMT_H */
