// aie_gemm_i16 (kernel shared with aie_gemm_bf16q) kernels: one tile of a GEMM chain (SPEC_Q.md stream protocol), int16 data, integer MAC.
//   data stream (32-bit words = 2 int16) : the A block rows, then the B columns, tile to tile
//   cascade (accfloat = 256-bit vector)  : the results on their way to the last tile, GEMM_KS beats per B column;
//                                          a beat = the 6 int32 results of one tile, lanes 0..5 (kernels.cc)
//   result stream (int32)                : written by the last tile only: per B column 6 words per tile, chain order
// Three variants, by position in the chain: first (no cascade input), mid, last (no data output, result stream).
#ifndef GEMM_BF16Q_KERNELS_H
#define GEMM_BF16Q_KERNELS_H

#include <adf.h>
#include "config.h"

// per-tile state: the 6 A rows, interleaved for the MAC: block m (32 bytes) = { a[r][2m], a[r][2m+1] } for r = 0..7
// (rows 6, 7 unused: never written, their lanes are never read out) = 600 x 32 B = 19.2 KB
struct gemm_state {
    alignas(32) int16 a[GEMM_KP * 16];
};

class gemm_first {
    gemm_state s;
public:
    gemm_first() {}
    void run(input_stream<int32> *din, output_stream<int32> *dout, output_cascade<float> *cout);
    static void registerKernelClass() { REGISTER_FUNCTION(gemm_first::run); }
};

class gemm_mid {
    gemm_state s;
    int c;      // position in the chain = number of upstream tiles
public:
    gemm_mid(int col) : c(col) {}
    void run(input_stream<int32> *din, input_cascade<float> *cin, output_stream<int32> *dout, output_cascade<float> *cout);
    static void registerKernelClass() { REGISTER_FUNCTION(gemm_mid::run); }
};

class gemm_last {
    gemm_state s;
#if GEMM_RES_PAD > 0
    char pad[GEMM_RES_PAD];                     // puts res into its own memory bank (config.h)
#endif
    alignas(32) int32 res[2 * GEMM_RES_WORDS];  // two result buffers (ping-pong by column), see kernels.cc
    int c;
public:
    gemm_last(int col) : c(col) {}
    void run(input_stream<int32> *din, input_cascade<float> *cin, output_stream<int32> *rout);
    static void registerKernelClass() { REGISTER_FUNCTION(gemm_last::run); }
};

#endif
