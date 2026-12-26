// gemm_fmt.h: the bf16 format plugged into the shared GEMM harness (arm/gemm_common/gemm_layout.h, gemm_harness.h,
// gemm_simfiles.h). Include BEFORE gemm_layout.h. All arithmetic lives in gemm_bf16_ref.h.
#ifndef GEMM_FMT_H
#define GEMM_FMT_H

#include "gemm_bf16_ref.h"

#define GEMM_FMT_NAME "bf16"
typedef bf16_t gemm_elem_t;     // A, B: bfloat16 = top 16 bits of an fp32
typedef float gemm_res_t;       // C: fp32

#define GEMM_FMT_PEAK_NOTE "8 TOPS = 400 tiles x 8 fp32 MAC/cycle x 1.25 GHz (bf16 widened exactly to fp32 on the tile)"

// row-major A[M][K], B[K][N]: bf16 of uniform values in [-1, 1)
static inline void gemm_fmt_gen(gemm_elem_t *A, gemm_elem_t *B, int M, int K, int N, uint32_t seed)
{
    gemm_bf16_fill(A, (size_t)M * K, seed * 2u + 1u);
    gemm_bf16_fill(B, (size_t)K * N, seed * 2u + 2u);
}

// one C element in the AIE kernel's exact arithmetic: a = a row of A, b = a column of B, both contiguous.
// Every product of two bf16 is exact in fp32, so a fused multiply-add (aarch64 contracts by default) gives the same
// bits as mul + add; only the lane structure and the reduction order matter, and they are explicit here.
static inline gemm_res_t gemm_fmt_dot(const gemm_elem_t *a, const gemm_elem_t *b, int K)
{
    float acc[GEMM_BF16_LANES] = {0, 0, 0, 0, 0, 0, 0, 0};
    for (int i = 0; i < K; i += GEMM_BF16_LANES)
        for (int l = 0; l < GEMM_BF16_LANES; l++)
            acc[l] += bf16_unpack(a[i + l]) * bf16_unpack(b[i + l]);
    float r = acc[0];
    for (int l = 1; l < GEMM_BF16_LANES; l++) r = r + acc[l];
    return r;
}

// bit-exact
static inline int gemm_fmt_same(gemm_res_t got, gemm_res_t ref) { return gemm_f32_bits(got) == gemm_f32_bits(ref); }
// relative error, for the report
static inline double gemm_fmt_err(gemm_res_t got, gemm_res_t ref)
{
    double d = (double)got - (double)ref, r = ref < 0 ? -(double)ref : (double)ref;
    if (d < 0) d = -d;
    return d / (r > 1e-30 ? r : 1e-30);
}

#endif
