// Sliding-window pattern matching on the AI Engine: the problem of gpu/swpm.cu (data, threshold, error bound) and the stream of a run
// (aie/pm_tile.h), shared by the host program (../sw/src/pm.cpp) and the simulations of the graph.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "aie/pm_cfg.h"

// swpm.cu: deterministic pseudo-random value in [-1, 1] of an index
static inline float pm_prand(uint64_t x) {
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    x ^= x >> 31;
    return ((double)(x >> 11) / (double)(1ull << 53)) * 2.0 - 1.0;
}

// swpm.cu: the pattern, values [i0, i1) of the stream, and the three embedded copies of the pattern (offset in a stream of 2^28 values,
// perturbation); in a shorter stream the offsets scale to its length
#define PM_N_EMBED 3
static const struct { long long off; float pert; } PM_EMBED[PM_N_EMBED] = {{12345678LL, 0.02f}, {150000000LL, 0.05f}, {240000000LL, 0.0999f}};
static inline long long pm_embed_off(int e, size_t n) {
    return (long long)((unsigned __int128)PM_EMBED[e].off * (n - PM_WIN) / ((1ull << 28) - PM_WIN));
}
static inline void pm_gen_pattern(float *P) {
    for (int j = 0; j < PM_WIN; j++) P[j] = pm_prand(0xABCDEF00ull + j);
}
static inline void pm_gen_stream(float *S, size_t i0, size_t i1) {
    for (size_t i = i0; i < i1; i++) S[i] = pm_prand(i);
}
static inline void pm_embed(float *S, const float *P, size_t n) {
    for (int e = 0; e < PM_N_EMBED; e++)
        for (int j = 0; j < PM_WIN; j++) S[pm_embed_off(e, n) + j] = P[j] + PM_EMBED[e].pert * pm_prand(0x5000000000ull + e * PM_WIN + j);
}

// swpm.cu: SSD threshold T = thr^2 * WIN and the bound gamma of the FP32 rounding error of an SSD, relative to the SSD
static inline float pm_threshold(float thr) { return thr * thr * (float)PM_WIN; }
static inline float pm_gamma() {
    const double u = std::ldexp(1.0, -24);
    return (float)(((double)(PM_WIN + 2) * u) / (1.0 - (double)(PM_WIN + 2) * u));
}
// swpm.cu: 1 = certified match, 0 = uncertain (decided in FP64), -1 = certified no match
static inline int pm_classify(float ssd, float T, float gamma) {
    if (ssd * (1.0f - gamma) > T) return -1;
    return ssd * (1.0f + gamma) <= T ? 1 : 0;
}
// the exact SSD of a position, in FP64
static inline double pm_ssd64(const float *S, const float *P, size_t pos) {
    double s = 0.0;
    for (int j = 0; j < PM_WIN; j++) {
        const double d = (double)S[pos + j] - (double)P[j];
        s += d * d;
    }
    return s;
}

// The stream of a run of nb blocks (8 nb positions): PM_PREFIX values of header and pattern, then pm_values(nb) values of the stream
// (S, zeros after its end). The graph returns 8 lanes per position, and the vFPGA (hw/src/hls/pm_pack) their sum, the SSD.
#define PM_PREFIX (PM_HDR + PM_WIN)
static inline size_t pm_values(uint32_t nb) { return (size_t)PM_LANES * nb + PM_WIN; }
static inline void pm_prefix(float *dst, const float *P, uint32_t nb) {
    memset(dst, 0, PM_HDR * sizeof(float));
    memcpy(dst, &nb, sizeof(nb));
    // tile c keeps the first segment it receives, its own: segment PM_NT - 1 - c
    for (int c = 0; c < PM_NT; c++) memcpy(dst + PM_HDR + (size_t)c * PM_SEG, P + (size_t)(PM_NT - 1 - c) * PM_SEG, PM_SEG * sizeof(float));
}

// the SSD of a position from the 8 lanes of the graph, in the order of the vFPGA
static inline float pm_lane_sum(const float *l) { return ((l[0] + l[1]) + (l[2] + l[3])) + ((l[4] + l[5]) + (l[6] + l[7])); }
