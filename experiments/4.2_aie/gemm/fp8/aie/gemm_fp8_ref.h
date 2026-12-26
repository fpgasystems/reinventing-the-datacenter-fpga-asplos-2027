/*
 * gemm_fp8_ref.h: the fp8 format and the reference GEMM of aie_gemm_fp8.
 * ONE header, plain C / C++, included by the x86sim golden generator, the verifier and the ARM app.
 *
 * Format (default): OCP 8-bit float E4M3: 1 sign, 4 exponent bits (bias 7), 3 mantissa bits, subnormals,
 *   no infinities, 0x7f / 0xff = NaN.          value = (-1)^s * (8+m) * 2^(e-10)   e >= 1
 *                                              value = (-1)^s *    m  * 2^-9       e == 0
 * -DFP8_E5M2: OCP E5M2: 1 sign, 5 exponent bits (bias 15), 2 mantissa bits, subnormals,
 *   0x7c / 0xfc = inf, 0x7d..0x7f / 0xfd..0xff = NaN.
 *
 * The non-finite codes are never generated (fp8_gen) and the AIE kernel does not treat them specially:
 * tile and reference both decode them with the normal-number formula (E4M3 0x7f -> 480, E5M2 0x7c -> 65536 ...),
 * so a stray one still compares equal; it is simply not a NaN / inf.
 *
 * Arithmetic: every element is widened EXACTLY to fp32; products and accumulation are fp32; C is fp32.
 *   A product of two fp8 values has at most 8 significant bits and an exponent far inside the fp32 range, so it is
 *   exact in fp32: fused and non-fused multiply-add give the same bits. (The tile computes with A * 2^G and
 *   B * 2^-G, G = 117 for E4M3, because its fp unit flushes denormals and the fp8 subnormals are normalised by the
 *   integer decode; all scalings are exact powers of two, so products and sums are these same fp32 values.)
 *   A zero result is always +0 (accumulators start at +0; round to nearest gives +0 for x + -x and +0 + -0). The only rounding is the fp32 add of the
 *   accumulation (round to nearest even), so the result depends on the accumulation ORDER only, fixed here to the
 *   order of the AIE kernel:
 *     - 8 lanes: element k of the dot product belongs to lane k % 8, chunk n = k / 8;
 *     - GEMM_NACC accumulator vectors per row: chunk n is accumulated into accumulator n % GEMM_NACC, n ascending,
 *       every accumulator starts at +0;
 *     - the accumulators are added in order: t = acc[0]; t += acc[1]; ...
 *     - lane reduction: s[i] = t[i] + t[i+4] (i = 0..3); u[i] = s[i] + s[i+2] (i = 0,1); c = u[0] + u[1].
 */
#ifndef GEMM_FP8_REF_H
#define GEMM_FP8_REF_H

#include <stdint.h>
#include <string.h>
#include <math.h>

#include "gemm_fp8_cfg.h"      /* GEMM_NACC */

#ifdef FP8_E5M2
#define FP8_EXP_BITS 5
#define FP8_MAN_BITS 2
#define FP8_NAME "E5M2"
#else
#define FP8_EXP_BITS 4
#define FP8_MAN_BITS 3
#define FP8_NAME "E4M3"
#endif
#define FP8_BIAS     ((1 << (FP8_EXP_BITS - 1)) - 1)
#define FP8_MAN_MASK ((1 << FP8_MAN_BITS) - 1)
#define FP8_EXP_MASK ((1 << FP8_EXP_BITS) - 1)

/* ------------------------------------------------------------------ format */

/* 1 for a finite code (zeros, subnormals, normals), 0 for NaN / inf codes */
static inline int fp8_is_finite(uint8_t b)
{
#ifdef FP8_E5M2
    return (b & 0x7f) < 0x7c;
#else
    return (b & 0x7f) != 0x7f;
#endif
}

/* THE decode: fp8 code -> fp32, exact. (The AIE kernel computes the same value with integer vector ops.) */
static inline float fp8_decode(uint8_t b)
{
    const int s = b >> 7;
    const int e = (b >> FP8_MAN_BITS) & FP8_EXP_MASK;
    const int m = b & FP8_MAN_MASK;
    float v;
    if (e == 0) v = ldexpf((float)m, 1 - FP8_BIAS - FP8_MAN_BITS);
    else        v = ldexpf((float)((1 << FP8_MAN_BITS) + m), e - FP8_BIAS - FP8_MAN_BITS);
    return s ? -v : v;
}

/* the same as a 256-entry table (the ARM reference decodes 3.5e9 elements) */
static inline const float *fp8_table(void)
{
#ifdef __cplusplus
    struct T { float v[256]; T() { for (int i = 0; i < 256; i++) v[i] = fp8_decode((uint8_t)i); } };
    static const T t;                       /* thread-safe initialisation */
    return t.v;
#else
    static float v[256];
    static int ready;
    if (!ready) { int i; for (i = 0; i < 256; i++) v[i] = fp8_decode((uint8_t)i); ready = 1; }
    return v;
#endif
}

/* largest finite magnitude */
static inline float fp8_max(void)
{
#ifdef FP8_E5M2
    return fp8_decode(0x7b);
#else
    return fp8_decode(0x7e);
#endif
}

/* fp32 -> fp8, round to nearest even, saturating to +-max; NaN -> +0 (never produces a non-finite code) */
static inline uint8_t fp8_encode(float f)
{
    uint8_t s = signbit(f) ? 0x80 : 0;
    float a = fabsf(f);
    uint8_t lo = 0, hi;
#ifdef FP8_E5M2
    hi = 0x7b;
#else
    hi = 0x7e;
#endif
    if (!(a == a)) return 0;
    if (a >= fp8_decode(hi)) return s | hi;
    /* binary search the largest code whose value is <= a (codes are monotonic in magnitude) */
    while (hi - lo > 1) {
        uint8_t mid = (uint8_t)((lo + hi) / 2);
        if (fp8_decode(mid) <= a) lo = mid; else hi = mid;
    }
    {
        float dl = a - fp8_decode(lo), dh = fp8_decode(hi) - a;
        if (dl < dh) return s | lo;
        if (dh < dl) return s | hi;
        return s | ((lo & 1) ? hi : lo);
    }
}

/* ------------------------------------------------------------------ data */

static inline uint32_t fp8_lcg(uint32_t *st)
{
    *st = *st * 1664525u + 1013904223u;
    return *st >> 8;
}

/*
 * Fill n fp8 elements with pseudo-random FINITE codes. Every finite code (both zeros, every subnormal, every
 * normal) appears at least once when n >= 256: the first 256 positions of a random stride-walk are a sweep.
 */
static inline void fp8_gen(uint8_t *p, size_t n, uint32_t seed)
{
    uint32_t st = seed * 2654435761u + 12345u;
    size_t i;
    for (i = 0; i < n; i++) {
        uint8_t b;
        do { b = (uint8_t)fp8_lcg(&st); } while (!fp8_is_finite(b));
        p[i] = b;
    }
    if (n >= 256) {
        /* sweep of all codes at positions spread over the array (n/256 apart, offset by the seed) */
        size_t step = n / 256, off = (size_t)(seed % (step ? step : 1));
        unsigned c;
        for (c = 0; c < 256; c++)
            if (fp8_is_finite((uint8_t)c)) p[off + c * step] = (uint8_t)c;
    }
}

/* ------------------------------------------------------------------ reference GEMM */

/* one dot product in the kernel's accumulation order; a, b: n fp32 values, n % 8 == 0 */
static inline float fp8_dot_f32(const float *a, const float *b, int n)
{
    float acc[GEMM_NACC][8];
    float t[8];
    int k, l, q;
    memset(acc, 0, sizeof(acc));
    for (k = 0; k < n; k += 8) {
        float *ac = acc[(k / 8) % GEMM_NACC];
        for (l = 0; l < 8; l++) {
            const float p = a[k + l] * b[k + l];     /* exact (see header) */
            ac[l] = ac[l] + p;
        }
    }
    for (l = 0; l < 8; l++) {
        t[l] = acc[0][l];
        for (q = 1; q < GEMM_NACC; q++) t[l] = t[l] + acc[q][l];
    }
    {
        const float s0 = t[0] + t[4], s1 = t[1] + t[5], s2 = t[2] + t[6], s3 = t[3] + t[7];
        const float u0 = s0 + s2, u1 = s1 + s3;
        return u0 + u1;
    }
}

/*
 * C[M][N] (fp32, row-major) = A[M][K] (fp8, row-major) * B, where B is given TRANSPOSED: bt[j*K + k] = B[k][j]
 * (exactly the layout of the B^T stream). af / btf: caller-provided fp32 scratch of M*K and N*K floats, or NULL
 * (then decoded on the fly, slower).
 */
static inline void fp8_gemm_ref(const uint8_t *a, const uint8_t *bt, float *c, int M, int N, int K,
                                float *af, float *btf)
{
    int i, j, k;
    if (af && btf) {
        const float *t = fp8_table();
        for (i = 0; i < M * K; i++) af[i] = t[a[i]];
        for (i = 0; i < N * K; i++) btf[i] = t[bt[i]];
        for (i = 0; i < M; i++)
            for (j = 0; j < N; j++)
                c[(size_t)i * N + j] = fp8_dot_f32(af + (size_t)i * K, btf + (size_t)j * K, K);
    } else {
        float ar[K], br[K];
        for (i = 0; i < M; i++) {
            for (k = 0; k < K; k++) ar[k] = fp8_decode(a[(size_t)i * K + k]);
            for (j = 0; j < N; j++) {
                for (k = 0; k < K; k++) br[k] = fp8_decode(bt[(size_t)j * K + k]);
                c[(size_t)i * N + j] = fp8_dot_f32(ar, br, K);
            }
        }
    }
}

/* rows [i0, i1) only (for a multi-threaded reference on the ARM); af/btf must already hold the decoded matrices */
static inline void fp8_gemm_ref_rows(const float *af, const float *btf, float *c, int i0, int i1, int N, int K)
{
    int i, j;
    for (i = i0; i < i1; i++)
        for (j = 0; j < N; j++)
            c[(size_t)i * N + j] = fp8_dot_f32(af + (size_t)i * K, btf + (size_t)j * K, K);
}

/* bit-exact compare; returns the number of mismatching elements, *first = index of the first one (or -1) */
static inline size_t fp8_compare(const float *got, const float *ref, size_t n, long *first)
{
    size_t i, bad = 0;
    if (first) *first = -1;
    for (i = 0; i < n; i++) {
        uint32_t g, r;
        memcpy(&g, got + i, 4);
        memcpy(&r, ref + i, 4);
        if (g != r) {
            if (!bad && first) *first = (long)i;
            bad++;
        }
    }
    return bad;
}

#endif
