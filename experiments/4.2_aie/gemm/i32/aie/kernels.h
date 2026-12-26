/*
 * aie_gemm_i32 kernels: one tile of a chain (SPEC.md "Stream protocol of chain r").
 *
 *   data stream   : A chunk (the tile keeps the first RPT rows it receives, forwards the rest), then N columns of B
 *                   (K int32 each), every column forwarded downstream while its RPT dot products are computed.
 *   result stream : per column the 3c results of the upstream tiles, then this tile's 3.
 *
 * The compute is overlapped with BOTH forwards in one loop: an iteration reads 8 stream words (two 128-bit reads),
 * forwards them, does 3 MACs of 8 x int32 (one per row of A) and forwards ONE result word of the previous column.
 * So a column costs K = 1200 stream cycles and nothing else; the results of column j travel during column j + 1
 * (and after the last column in a short flush loop).
 *
 * Three variants by position: first (no upstream results), middle, last (no data forward).
 */
#ifndef GEMM_I32_KERNELS_H
#define GEMM_I32_KERNELS_H

#include <adf.h>
#include "gemm_cfg.h"

/* c = position in the chain (0 .. nt - 1), nt = tiles of the chain */
class gemm_i32_first {
    int nfwd_;                                   /* rows of A to forward downstream */
    alignas(32) int32 a_[GEMM_RPT * GEMM_K];
public:
    gemm_i32_first(int c, int nt);
    void run(input_stream<int32> *din, output_stream<int32> *dout, output_stream<int32> *rout);
    static void registerKernelClass() { REGISTER_FUNCTION(gemm_i32_first::run); }
};

class gemm_i32_mid {
    int nfwd_, nres_;                            /* nres = result words per column from upstream = RPT * c */
    alignas(32) int32 a_[GEMM_RPT * GEMM_K];
public:
    gemm_i32_mid(int c, int nt);
    void run(input_stream<int32> *din, input_stream<int32> *rin, output_stream<int32> *dout, output_stream<int32> *rout);
    static void registerKernelClass() { REGISTER_FUNCTION(gemm_i32_mid::run); }
};

class gemm_i32_last {
    int nres_;
    alignas(32) int32 a_[GEMM_RPT * GEMM_K];
public:
    gemm_i32_last(int c, int nt);
    void run(input_stream<int32> *din, input_stream<int32> *rin, output_stream<int32> *rout);
    static void registerKernelClass() { REGISTER_FUNCTION(gemm_i32_last::run); }
};

#endif
