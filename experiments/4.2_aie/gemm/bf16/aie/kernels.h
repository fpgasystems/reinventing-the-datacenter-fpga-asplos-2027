// aie_gemm_bf16 kernels: one tile of a GEMM chain (SPEC.md stream protocol).
//   data stream (int16 = bf16 bits)  : A chunk rows, then the B columns, tile to tile
//   cascade (accfloat, 8 fp32 lanes) : the results on their way to the last tile, GEMM_KS beats per B column;
//                                      a beat = the 3 results of one tile in lanes 0..2 (kernels.cc)
//   result stream (int32 = fp32 bits): written by the last tile only: per B column 3 words per tile, in chain order
// Three variants, by position in the chain: first (no cascade input), mid, last (no data output, result stream).
#ifndef GEMM_BF16_KERNELS_H
#define GEMM_BF16_KERNELS_H

#include <adf.h>
#include "config.h"

// per-tile state: the 3 A rows widened to fp32 (3 x 1200 x 4 B = 14.4 KB), the accumulators and the results of a
// column
struct gemm_state {
    alignas(32) float a[GEMM_RPT][GEMM_K];
    alignas(32) float sv[GEMM_RPT][8];      // the accumulators at the end of a column (reduction operands)
    alignas(32) int32 own[8];
    alignas(32) float cb[8];                // the cascade beat in flight (GEMM_CAS_MEM)
};

class gemm_first {
    gemm_state s;
public:
    gemm_first() {}
    void run(input_stream<int16> *din, output_stream<int16> *dout, output_cascade<float> *cout);
    static void registerKernelClass() { REGISTER_FUNCTION(gemm_first::run); }
};

class gemm_mid {
    gemm_state s;
    int c;      // position in the chain = number of upstream tiles
public:
    gemm_mid(int col) : c(col) {}
    void run(input_stream<int16> *din, input_cascade<float> *cin, output_stream<int16> *dout,
             output_cascade<float> *cout);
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
    void run(input_stream<int16> *din, input_cascade<float> *cin, output_stream<int32> *rout);
    static void registerKernelClass() { REGISTER_FUNCTION(gemm_last::run); }
};

#endif
