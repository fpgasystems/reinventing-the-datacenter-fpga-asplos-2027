/*
 * aie_gemm_fp8q kernels: one tile of a GEMM chain, int8 x int8 -> int32 (gemm_coord/SPEC_Q.md; arithmetic and data
 * in gemm_fmt.h). Three port shapes by position in the chain; the code is one template in gemm_fp8q.cc.
 *   data stream (32-bit words = 4 int8) : the chain's A block, then its B columns, tile to tile
 *   cascade (v8int32 beats)             : results on their way to the last tile, GQ_BEATS beats per B column,
 *                                         a beat = the 6 results of one tile in lanes 0..5
 *   result stream (int32)               : written by the last tile only
 */
#ifndef GEMM_FP8Q_KERNELS_H
#define GEMM_FP8Q_KERNELS_H

#include <adf.h>
#include "gemm_cfg.h"

/* the 6 rows of A of this tile, in blocks of 16 columns: block b = [row0 16 B][row1][row2][row3][row4][row5] = 96 B =
   three 256-bit vectors = the x operand of one MAC */
struct gq_state {
    alignas(32) int8 a[GQ_BLKS * 96];
};

class GemmQFirst {
    gq_state s;
    int c;      /* position in the chain */
public:
    GemmQFirst(int pos) : c(pos) {}
    void run(input_stream_int32 *din, output_stream_int32 *dout, output_cascade<int32> *cout);
    static void registerKernelClass() { REGISTER_FUNCTION(GemmQFirst::run); }
};

class GemmQMid {
    gq_state s;
    int c;
public:
    GemmQMid(int pos) : c(pos) {}
    void run(input_stream_int32 *din, input_cascade<int32> *cin, output_stream_int32 *dout, output_cascade<int32> *cout);
    static void registerKernelClass() { REGISTER_FUNCTION(GemmQMid::run); }
};

class GemmQLast {
    gq_state s;
    int c;
public:
    GemmQLast(int pos) : c(pos) {}
    void run(input_stream_int32 *din, input_cascade<int32> *cin, output_stream_int32 *rout);
    static void registerKernelClass() { REGISTER_FUNCTION(GemmQLast::run); }
};

#endif
