// The bf16 GEMM as the graph of a Coyote vFPGA: the kernels and placement of opendpu's graph, but ports in[] and out[] instead of
// PLIOs; Coyote (comp_aie.tcl) creates and places the PLIOs. Stream r feeds chain r (AIE row r) and returns its results:
// in[r] -> tile 0 -> ... -> tile T-1 on the data stream (A chunk, then B^T); results tile to tile on the cascade, last tile -> out[r].
#pragma once

#include <adf.h>
#include "config.h"
#include "kernels.h"

// The cascade runs west -> east in even rows and east -> west in odd rows, and a chain follows it:
// chain position c sits in column c (even rows) or GEMM_TILES-1-c (odd rows).
#define GEMM_COL(c, r) (((r) & 1) ? (GEMM_TILES - 1 - (c)) : (c))

class vfpga_graph : public adf::graph {
public:
    adf::port<adf::input> in[GEMM_CHAINS];
    adf::port<adf::output> out[GEMM_CHAINS];
    adf::kernel k[GEMM_CHAINS][GEMM_TILES];

    vfpga_graph()
    {
        using namespace adf;
        for (int r = 0; r < GEMM_CHAINS; r++) {
            for (int c = 0; c < GEMM_TILES; c++) {
                if (c == 0) {
                    k[r][c] = kernel::create_object<gemm_first>();
                } else if (c == GEMM_TILES - 1) {
                    k[r][c] = kernel::create_object<gemm_last>(c);
                } else {
                    k[r][c] = kernel::create_object<gemm_mid>(c);
                }
                source(k[r][c]) = "kernels.cc";
                runtime<ratio>(k[r][c]) = 0.95;
                location<kernel>(k[r][c]) = tile(GEMM_COL(c, r), r);
            }
            connect<stream>(in[r], k[r][0].in[0]);
            for (int c = 0; c + 1 < GEMM_TILES; c++) {
                // data: stream out[0] -> in[0]; results: cascade out[1] -> in[1]
                connect<stream>(k[r][c].out[0], k[r][c + 1].in[0]);
                connect<cascade>(k[r][c].out[1], k[r][c + 1].in[1]);
            }
            connect<stream>(k[r][GEMM_TILES - 1].out[0], out[r]);
        }
    }
};
