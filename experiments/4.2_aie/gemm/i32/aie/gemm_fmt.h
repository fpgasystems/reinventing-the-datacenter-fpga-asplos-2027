/*
 * aie_gemm_i32: the format header (API in arm/gemm_common/gemm_layout.h). The ONE place the i32 arithmetic is defined
 * for the host side: included by the x86sim / aiesim golden (sim/simfiles.cpp) and by the ARM app (arm/aie_gemm_i32).
 *
 * int32 with wraparound, as aie/aie_gmio: C[i][j] = sum_k A[i][k] * B[k][j] mod 2^32. The AIE kernel (gemm_i32.cc)
 * accumulates 8 lanes of 80-bit accumulators and truncates each to 32 bits before the lane sum; modulo 2^32 that is
 * this plain sum in any order, so the compare is bit-exact.
 */
#ifndef GEMM_FMT_H
#define GEMM_FMT_H

#include <cstdint>
#include <cmath>

#define GEMM_FMT_NAME "i32"
#define GEMM_FMT_PEAK_NOTE "400 tiles x 8 int32 MAC/cycle x 1.25 GHz"
typedef int32_t gemm_elem_t;
typedef int32_t gemm_res_t;

/* full-range values: every bit of the 32 x 32 multiply and of the wraparound is exercised */
static inline void gemm_fmt_gen(gemm_elem_t *A, gemm_elem_t *B, int M, int K, int N, uint32_t seed) {
    uint64_t s = 0x9E3779B97F4A7C15ull ^ ((uint64_t)seed << 32 | seed);
    auto next = [&s]() -> uint32_t {            /* xorshift64* */
        s ^= s >> 12; s ^= s << 25; s ^= s >> 27;
        return (uint32_t)((s * 0x2545F4914F6CDD1Dull) >> 32);
    };
    for (long i = 0; i < (long)M * K; i++) A[i] = (int32_t)next();
    for (long i = 0; i < (long)K * N; i++) B[i] = (int32_t)next();
}
static inline gemm_res_t gemm_fmt_dot(const gemm_elem_t *a, const gemm_elem_t *b, int K) {
    uint32_t acc = 0;
    for (int k = 0; k < K; k++) acc += (uint32_t)a[k] * (uint32_t)b[k];
    return (int32_t)acc;
}
static inline int gemm_fmt_same(gemm_res_t got, gemm_res_t ref) { return got == ref; }
static inline double gemm_fmt_err(gemm_res_t got, gemm_res_t ref) { return std::fabs((double)got - (double)ref); }

#endif /* GEMM_FMT_H */
