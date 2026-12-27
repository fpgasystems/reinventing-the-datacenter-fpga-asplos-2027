/*
 * aie_gemm_i8: the format header (API in arm/gemm_common/gemm_layout.h). The ONE place the i8 arithmetic is defined for
 * the host side: included by the x86sim / aiesim golden (sim/simfiles.cpp) and by the ARM app (arm/aie_gemm_i8).
 *
 * Native int8 GEMM, no quantization: C[i][j] = sum_k A[i][k] * B[k][j] as int32, EXACT (|sum| <= 1200 * 2^14 < 2^25:
 * no wraparound, no rounding, no saturation anywhere). The AIE kernel (gemm_i8.cc) accumulates each row in one 48-bit
 * lane and reads it out without a shift, so any summation order gives these bits.
 * Geometry (SPEC_Q.md): 2 column groups, 6 rows of A per tile.
 */
#ifndef GEMM_FMT_H
#define GEMM_FMT_H

#include <cstdint>
#include <cmath>

#ifndef GEMM_NCG
#define GEMM_NCG 2
#endif
#ifndef GEMM_RPT
#define GEMM_RPT 6
#endif

#define GEMM_FMT_NAME "i8"
/* AIE core clock of this shell = 1000 MHz. One int8 MAC instruction (mac16 / mac8) = 128 products per cycle per tile
   (NOTE_int_mac.md: a GEMM can use all 128 with a v128int8 x; this kernel uses 96 = 6 rows x 16 k):
   400 tiles x 128 MAC x 1e9 x 2 = 102.4 TOPS as the MAC-unit peak. */
#define GEMM_FMT_PEAK_TOPS 102.4
#define GEMM_FMT_PEAK_NOTE "400 tiles x 128 int8 MAC/cycle x 1.0 GHz; stream bound of this bitstream incl. the A load: 12.8 TOPS"
typedef int8_t gemm_elem_t;
typedef int32_t gemm_res_t;

/* uniform full-range int8 (-128 .. 127), plus a few saturated rows / columns: row 0 of A and column 0 of B all -128,
   row 1 / column 1 all 127 -> C[0][0] = 1200 * 2^14, the largest possible sum */
static inline void gemm_fmt_gen(gemm_elem_t *A, gemm_elem_t *B, int M, int K, int N, uint32_t seed) {
    uint64_t s = 0x9E3779B97F4A7C15ull ^ ((uint64_t)seed << 32 | seed);
    auto next = [&s]() -> uint32_t {            /* xorshift64* */
        s ^= s >> 12; s ^= s << 25; s ^= s >> 27;
        return (uint32_t)((s * 0x2545F4914F6CDD1Dull) >> 32);
    };
    for (long i = 0; i < (long)M * K; i++) A[i] = (int8_t)(next() >> 24);
    for (long i = 0; i < (long)K * N; i++) B[i] = (int8_t)(next() >> 24);
    if (M > 1 && N > 1) {
        for (int k = 0; k < K; k++) { A[k] = -128; A[(long)K + k] = 127; B[(long)k * N] = -128; B[(long)k * N + 1] = 127; }
    }
}
static inline gemm_res_t gemm_fmt_dot(const gemm_elem_t *a, const gemm_elem_t *b, int K) {
    int32_t acc = 0;
    for (int k = 0; k < K; k++) acc += (int32_t)a[k] * (int32_t)b[k];
    return acc;
}
static inline int gemm_fmt_same(gemm_res_t got, gemm_res_t ref) { return got == ref; }
static inline double gemm_fmt_err(gemm_res_t got, gemm_res_t ref) { return std::fabs((double)got - (double)ref); }

#endif /* GEMM_FMT_H */
