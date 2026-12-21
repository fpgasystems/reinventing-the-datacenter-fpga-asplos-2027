/**
 * MIT Licence
 * Copyright (c) 2026, Systems Group, ETH Zurich
 * All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

// Software references of the apps in hw/apps: each function computes what the app computes on one stream.

// AES S-box (FIPS-197)
static const uint8_t SBOX[256] = {
    0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7, 0xab, 0x76,
    0xca, 0x82, 0xc9, 0x7d, 0xfa, 0x59, 0x47, 0xf0, 0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0,
    0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f, 0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15,
    0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07, 0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75,
    0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0, 0x52, 0x3b, 0xd6, 0xb3, 0x29, 0xe3, 0x2f, 0x84,
    0x53, 0xd1, 0x00, 0xed, 0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58, 0xcf,
    0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c, 0x9f, 0xa8,
    0x51, 0xa3, 0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5, 0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2,
    0xcd, 0x0c, 0x13, 0xec, 0x5f, 0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73,
    0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88, 0x46, 0xee, 0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb,
    0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c, 0xc2, 0xd3, 0xac, 0x62, 0x91, 0x95, 0xe4, 0x79,
    0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a, 0xae, 0x08,
    0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a,
    0x70, 0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e, 0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e,
    0xe1, 0xf8, 0x98, 0x11, 0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf,
    0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16
};

// AES-128 encryption of one 16-byte block, bytes in FIPS-197 order
static void aes128_encrypt(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]) {
    // Key expansion: 11 round keys
    uint8_t rk[176];
    std::copy(key, key + 16, rk);
    uint8_t rcon = 0x01;
    for (int i = 16; i < 176; i += 4) {
        uint8_t t[4] = {rk[i - 4], rk[i - 3], rk[i - 2], rk[i - 1]};
        if (i % 16 == 0) {
            uint8_t t0 = t[0];
            t[0] = SBOX[t[1]] ^ rcon;
            t[1] = SBOX[t[2]];
            t[2] = SBOX[t[3]];
            t[3] = SBOX[t0];
            rcon = (rcon << 1) ^ ((rcon & 0x80) ? 0x1b : 0x00);
        }
        for (int j = 0; j < 4; j++) rk[i + j] = rk[i - 16 + j] ^ t[j];
    }

    uint8_t s[16];
    for (int i = 0; i < 16; i++) s[i] = in[i] ^ rk[i];
    for (int round = 1; round <= 10; round++) {
        // SubBytes and ShiftRows: state byte r + 4c takes byte r + 4((c + r) % 4)
        uint8_t t[16];
        for (int i = 0; i < 16; i++) t[i] = SBOX[s[(i + 4 * (i % 4)) % 16]];
        // MixColumns, except in the last round
        if (round < 10) {
            for (int c = 0; c < 16; c += 4) {
                uint8_t a[4], a2[4];
                for (int j = 0; j < 4; j++) {
                    a[j] = t[c + j];
                    a2[j] = (a[j] << 1) ^ ((a[j] & 0x80) ? 0x1b : 0x00);
                }
                for (int j = 0; j < 4; j++) t[c + j] = a2[j] ^ a2[(j + 1) % 4] ^ a[(j + 1) % 4] ^ a[(j + 2) % 4] ^ a[(j + 3) % 4];
            }
        }
        for (int i = 0; i < 16; i++) s[i] = t[i] ^ rk[16 * round + i];
    }
    std::copy(s, s + 16, out);
}

// aes: AES-128 in ECB mode with the fixed key AES_KEY of hw/apps/aes/vfpga_top.svh. Each 128-bit lane of the stream is
// one block whose most significant byte is FIPS byte 0, so each 16-byte block in memory is in reverse byte order.
static void aes_ref(const uint8_t *in, uint8_t *out, size_t len) {
    const uint8_t key[16] = {0x0f, 0x15, 0x71, 0xc9, 0x47, 0xd9, 0xe8, 0x59, 0x0c, 0xb7, 0xad, 0xd6, 0xaf, 0x7f, 0x67, 0x98};
    for (size_t b = 0; b < len; b += 16) {
        uint8_t block[16], enc[16];
        for (int i = 0; i < 16; i++) block[i] = in[b + 15 - i];
        aes128_encrypt(key, block, enc);
        for (int i = 0; i < 16; i++) out[b + 15 - i] = enc[i];
    }
}

// MurmurHash3 x64-128 of one 32-bit word, low 64 bits (hw/apps/hll/hls/hllsketch_16x32/hashes.hpp)
static uint64_t fmix64(uint64_t h) {
    h ^= h >> 33;
    h *= 0xff51afd7ed558ccdULL;
    h ^= h >> 33;
    h *= 0xc4ceb9fe1a85ec53ULL;
    h ^= h >> 33;
    return h;
}

static uint64_t murmur3_64(uint32_t data, uint64_t seed) {
    uint64_t k1 = data;
    k1 *= 0x87c37b91114253d5ULL;
    k1 = (k1 << 31) | (k1 >> 33);
    k1 *= 0x4cf5ad432745937fULL;
    uint64_t h1 = (seed ^ k1) ^ 4;  // 4: length in bytes
    uint64_t h2 = seed ^ 4;
    h1 += h2;
    h2 += h1;
    h1 = fmix64(h1);
    h2 = fmix64(h2);
    return h1 + h2;
}

// hll: HyperLogLog estimate of the number of distinct 32-bit words (hw/apps/hll/hls/hllsketch_16x32/HllSketch.hpp).
// Hash seed 0xDEADF00D, precision 14: the top 14 hash bits select the bucket, the rank is 1 + the leading zeros of the
// other 50 bits; linear counting while the raw estimate is at most 2.5 * 2^14 and some buckets are empty.
static float hll_ref(const uint32_t *items, size_t n) {
    const unsigned P = 14, M = 1u << P;
    std::vector<int> rank(M, 0);
    for (size_t i = 0; i < n; i++) {
        uint64_t h = murmur3_64(items[i], 0xDEADF00D);
        uint64_t rest = h << P;
        int r = rest ? 1 + __builtin_clzll(rest) : 1 + 64 - P;
        rank[h >> (64 - P)] = std::max(rank[h >> (64 - P)], r);
    }

    double sum = 0.0;  // sum of 2^-rank
    unsigned zeros = 0;
    for (int r : rank) {
        sum += std::ldexp(1.0, -r);
        zeros += (r == 0);
    }
    const float alpham2 = M * (M * (0.7213 / (1 + (1.079 / M))));
    float card = alpham2 / (float) sum;
    if (card <= 2.5 * M && zeros != 0) card = M * logf((float) M / (float) zeros);
    return card;
}

// dist: Euclidean distance and cosine similarity of two float vectors (hw/apps/dist/hls/calc_distance/calc_distance.cpp)
static std::pair<float, float> dist_ref(const float *a, const float *b, size_t n) {
    float sum = 0, dot_product = 0, norm_a = 0, norm_b = 0;
    for (size_t i = 0; i < n; i++) {
        float diff = a[i] - b[i];
        sum += diff * diff;
        dot_product += a[i] * b[i];
        norm_a += a[i] * a[i];
        norm_b += b[i] * b[i];
    }
    return {std::sqrt(sum), dot_product / (std::sqrt(norm_a) * std::sqrt(norm_b))};
}
