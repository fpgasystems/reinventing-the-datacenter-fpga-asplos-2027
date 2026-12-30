// Sliding-window pattern matching: one tile of the chain (graph.h). Tile c holds pattern segment g = PM_NT - 1 - c, the values
// P[512 g .. 512 g + 511], and adds sum_j (S[i + 512 g + j] - P[512 g + j])^2 to the partial SSD of tile c - 1, for blocks of 8 positions
// i. Stream of a run (32-bit words on din):
//   header : PM_HDR words, word 0 = number of blocks nb (8 nb positions)
//   pattern: PM_WIN values; tile c keeps the first PM_SEG values it receives and forwards the rest (segment PM_NT - 1 first)
//   stream : S[0 .. 8 nb + PM_WIN - 1]; a tile forwards every value it no longer needs, so the next tile gets the stream 512 values
//            later and all tiles work on the same positions
// Per block: one chunk of 8 values in, the oldest chunk out, and per position the partial SSD, 8 lanes, to the next tile on the cascade;
// the last tile sends the 8 lanes on sout (the SSD of the position is their sum).
#pragma once

#include <adf.h>
#include "pm_cfg.h"

#define PM_CHUNKS ((PM_SEG + PM_LANES) / 8)     // chunks of 8 values that a block reads: 65

// c = position in the chain, 0 .. PM_NT - 1
class pm_first {
    int nfwd_;                                   // values of the pattern and the stream to forward before the first block
    alignas(32) float pat_[PM_SEG];              // this tile's pattern segment
    alignas(32) float win_[2 * PM_CHUNKS * 8];   // window: ring of 65 chunks, stored twice, so that it is always contiguous
public:
    pm_first(int c);
    void run(input_stream<int32> *din, output_stream<int32> *dout, output_cascade<float> *cout);
    static void registerKernelClass() { REGISTER_FUNCTION(pm_first::run); }
};

class pm_mid {
    int nfwd_;
    alignas(32) float pat_[PM_SEG];
    alignas(32) float win_[2 * PM_CHUNKS * 8];
public:
    pm_mid(int c);
    void run(input_stream<int32> *din, input_cascade<float> *cin, output_stream<int32> *dout, output_cascade<float> *cout);
    static void registerKernelClass() { REGISTER_FUNCTION(pm_mid::run); }
};

class pm_last {
    alignas(32) float pat_[PM_SEG];
    alignas(32) float win_[2 * PM_CHUNKS * 8];
public:
    void run(input_stream<int32> *din, input_cascade<float> *cin, output_stream<int32> *sout);
    static void registerKernelClass() { REGISTER_FUNCTION(pm_last::run); }
};
