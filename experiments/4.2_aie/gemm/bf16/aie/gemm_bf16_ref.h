// gemm_bf16_ref.h: the ONE reference of the bf16 GEMM (plain C99 / C++, no dependencies beyond libc).
// Included by the x86sim / aiesim golden tool (sim/gemm_bf16_sim.c) and by the ARM app.
//
// Format   bfloat16 = the top 16 bits of an IEEE fp32 (truncation, not rounding): 1 sign, 8 exponent, 7 mantissa.
// Widening bf16 -> fp32 is exact: the 16 bits go to the top half of the word, the low half is 0.
// Product  a*b of two widened bf16 has a 16-bit significand: it is EXACT in fp32 (no rounding), so a fused and an
//          unfused multiply-add give the same bits; the only rounding is the fp32 addition (round to nearest even).
// Order    (must match the AIE kernel bit for bit)
//          8 lanes; lane l accumulates k = l, l+8, l+16, ... in increasing k, starting from +0.0:
//              acc[l] = acc[l] + a[k]*b[k]
//          reduction of the 8 lanes, sequential (kernels.cc: 7 fpadds into lane 0):
//              ((((((acc0+acc1)+acc2)+acc3)+acc4)+acc5)+acc6)+acc7
// Data     generated values are bf16 of uniform numbers in [-1, 1): no inf / nan / subnormal anywhere in the GEMM.
#ifndef GEMM_BF16_REF_H
#define GEMM_BF16_REF_H

#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GEMM_BF16_LANES 8
#define GEMM_BF16_ELEM_BYTES 2

typedef uint16_t bf16_t;

static inline uint32_t gemm_f32_bits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static inline float gemm_bits_f32(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }

// fp32 -> bf16: truncate to the top 16 bits
static inline bf16_t bf16_pack(float f) { return (bf16_t)(gemm_f32_bits(f) >> 16); }
// bf16 -> fp32: exact
static inline float bf16_unpack(bf16_t h) { return gemm_bits_f32((uint32_t)h << 16); }

// deterministic data: xorshift32, 24 random bits -> uniform in [-1, 1) -> bf16
static inline uint32_t gemm_bf16_rng(uint32_t *s)
{
    uint32_t x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    *s = x;
    return x;
}
static inline void gemm_bf16_fill(bf16_t *m, size_t n, uint32_t seed)
{
    uint32_t s = seed ? seed : 1u;
    for (size_t i = 0; i < n; i++) {
        int32_t r = (int32_t)(gemm_bf16_rng(&s) >> 8) - (1 << 23);      // [-2^23, 2^23)
        m[i] = bf16_pack((float)r * (1.0f / 8388608.0f));
    }
}

// the product of two bf16 values, exact in fp32 (computed in double so that no compiler contraction matters)
static inline float gemm_bf16_prod(bf16_t a, bf16_t b)
{
    return (float)((double)bf16_unpack(a) * (double)bf16_unpack(b));
}

// one dot product of length k (multiple of 8) of row a (unit stride) and b (stride bs), in the kernel's order
static inline float gemm_bf16_dot(const bf16_t *a, const bf16_t *b, size_t bs, size_t k)
{
    float acc[GEMM_BF16_LANES] = {0, 0, 0, 0, 0, 0, 0, 0};
    for (size_t i = 0; i < k; i += GEMM_BF16_LANES)
        for (int l = 0; l < GEMM_BF16_LANES; l++) {
            volatile float p = gemm_bf16_prod(a[i + l], b[(i + l) * bs]);   // volatile: never fused / reassociated
            acc[l] = acc[l] + p;
        }
    volatile float r = acc[0];
    for (int l = 1; l < GEMM_BF16_LANES; l++) r = r + acc[l];
    return r;
}

// fast variant of the same arithmetic for the ARM (A row widened once, B^T row-major so both operands are unit
// stride); gives the same bits as gemm_bf16_dot because every product is exact
static inline float gemm_bf16_dot_f32(const float *a, const float *bt, size_t k)
{
    float acc[GEMM_BF16_LANES] = {0, 0, 0, 0, 0, 0, 0, 0};
    for (size_t i = 0; i < k; i += GEMM_BF16_LANES)
        for (int l = 0; l < GEMM_BF16_LANES; l++)
            acc[l] += a[i + l] * bt[i + l];
    float r = acc[0];
    for (int l = 1; l < GEMM_BF16_LANES; l++) r = r + acc[l];
    return r;
}

// C (m x n, fp32, row-major) = A (m x k, bf16, row-major) * B (k x n, bf16, row-major)
static inline void gemm_bf16_ref(const bf16_t *A, const bf16_t *B, float *C, size_t m, size_t n, size_t k)
{
    for (size_t i = 0; i < m; i++)
        for (size_t j = 0; j < n; j++)
            C[i * n + j] = gemm_bf16_dot(A + i * k, B + j, n, k);
}

// compare bit for bit; returns the number of differing words, first mismatch index in *first (or -1),
// max relative error in *max_rel (for the report when it is not bit exact)
static inline size_t gemm_bf16_compare(const float *got, const float *ref, size_t n, long *first, double *max_rel)
{
    size_t bad = 0;
    double mr = 0;
    long f = -1;
    for (size_t i = 0; i < n; i++) {
        if (gemm_f32_bits(got[i]) != gemm_f32_bits(ref[i])) {
            if (f < 0) f = (long)i;
            bad++;
            double d = (double)got[i] - (double)ref[i], r = ref[i] < 0 ? -(double)ref[i] : (double)ref[i];
            if (d < 0) d = -d;
            d = d / (r > 1e-30 ? r : 1e-30);
            if (d > mr) mr = d;
        }
    }
    if (first) *first = f;
    if (max_rel) *max_rel = mr;
    return bad;
}

// ---- stream layout of chain r (SPEC.md): input = A chunk (rows r*rpc .. r*rpc+rpc-1, row-major) then B^T
// (column j of B for j = 0..n-1); output = fp32 column-major: for j: for i in chunk: C[r*rpc+i][j]
static inline void gemm_bf16_chain_input(const bf16_t *A, const bf16_t *B, size_t n, size_t k, size_t rpc, size_t r,
                                         bf16_t *out /* rpc*k + n*k elements */)
{
    memcpy(out, A + r * rpc * k, rpc * k * sizeof(bf16_t));
    bf16_t *bt = out + rpc * k;
    for (size_t j = 0; j < n; j++)
        for (size_t l = 0; l < k; l++)
            bt[j * k + l] = B[l * n + j];
}
static inline void gemm_bf16_chain_output(const float *chain /* n*rpc words */, float *C, size_t n, size_t rpc, size_t r)
{
    for (size_t j = 0; j < n; j++)
        for (size_t i = 0; i < rpc; i++)
            C[(r * rpc + i) * n + j] = chain[j * rpc + i];
}

#ifdef __cplusplus
}
#endif
#endif
