/*
 * aie_gemm_i16: the format header (API in arm/gemm_common/gemm_layout.h). The ONE place the i16 arithmetic is defined
 * for the host side: included by the x86sim / aiesim golden (sim/simfiles.cpp) and by the ARM app (arm/aie_gemm_i16).
 * Build with -DGEMM_NCG=2 -DGEMM_RPT=6.
 *
 * Native int16 operands (no quantization, no exponents), int32 result with WRAPAROUND:
 *     C[i][j] = low 32 bits of the exact sum_k A[i][k] * B[k][j]        (|sum| can reach 2^41)
 * The AIE kernel (kernels.cc) accumulates in 48-bit lanes (2 lanes per row, 600 products of < 2^30 each: no lane
 * overflows), reads each lane out truncated to its low 32 bits (lsrs, shift 0, saturation off) and adds the two lanes
 * modulo 2^32: that is this plain sum in any order, so the compare is bit exact.
 */
#ifndef GEMM_FMT_H
#define GEMM_FMT_H

#include <cstdint>
#include <cmath>

#define GEMM_FMT_NAME "i16"
/* integer MAC of the AIE1: 32 int16 products per instruction, AIE clock of this shell 1 GHz */
#define GEMM_FMT_PEAK_TOPS (400.0 * 32 * 1.0e9 * 2 / 1e12)
#define GEMM_FMT_PEAK_NOTE "400 tiles x 32 int16 MAC/cycle x 1.0 GHz"
typedef int16_t gemm_elem_t;
typedef int32_t gemm_res_t;

/* uniform full-range int16: every bit of the 16 x 16 multiply, the 48-bit lanes and the wraparound is exercised */
static inline void gemm_fmt_gen(gemm_elem_t *A, gemm_elem_t *B, int M, int K, int N, uint32_t seed) {
    uint64_t s = 0x9E3779B97F4A7C15ull ^ ((uint64_t)seed << 32 | seed);
    auto next = [&s]() -> uint32_t {            /* xorshift64* */
        s ^= s >> 12; s ^= s << 25; s ^= s >> 27;
        return (uint32_t)((s * 0x2545F4914F6CDD1Dull) >> 32);
    };
    for (long i = 0; i < (long)M * K; i++) A[i] = (int16_t)(next() >> 16);
    for (long i = 0; i < (long)K * N; i++) B[i] = (int16_t)(next() >> 16);
}
static inline gemm_res_t gemm_fmt_dot(const gemm_elem_t *a, const gemm_elem_t *b, int K) {
    uint32_t acc = 0;
    for (int k = 0; k < K; k++) acc += (uint32_t)((int32_t)a[k] * (int32_t)b[k]);
    return (int32_t)acc;
}
static inline int gemm_fmt_same(gemm_res_t got, gemm_res_t ref) { return got == ref; }
static inline double gemm_fmt_err(gemm_res_t got, gemm_res_t ref) { return std::fabs((double)got - (double)ref); }

#endif /* GEMM_FMT_H */
