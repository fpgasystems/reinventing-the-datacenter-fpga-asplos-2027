// The int8 GEMM as the graph of a Coyote vFPGA: the kernels and placement of opendpu's graph, but ports in[] and out[] instead of
// PLIOs; Coyote (comp_aie.tcl) creates and places the PLIOs. Stream r feeds chain r (AIE row r) and returns its results:
// in[r] -> tile 0 -> ... -> tile NT-1 on the stream; results tile to tile on the cascade, last tile -> out[r]. The cascade runs
// west -> east in even rows and east -> west in odd rows, and a chain follows it.
#pragma once

#include <adf.h>
#include "gemm_cfg.h"
#include "kernels.h"

#ifndef GEMM_FIFO_DEPTH
#define GEMM_FIFO_DEPTH 0
#endif

class vfpga_graph : public adf::graph {
public:
    adf::kernel k[GEMM_NCH][GEMM_NT];
    adf::port<adf::input> in[GEMM_NCH];
    adf::port<adf::output> out[GEMM_NCH];

    vfpga_graph()
    {
        using namespace adf;
        for (int r = 0; r < GEMM_NCH; r++) {
            for (int c = 0; c < GEMM_NT; c++) {
                if (c == 0) {
                    k[r][c] = kernel::create_object<GemmQFirst>(c);
                } else if (c == GEMM_NT - 1) {
                    k[r][c] = kernel::create_object<GemmQLast>(c);
                } else {
                    k[r][c] = kernel::create_object<GemmQMid>(c);
                }
                source(k[r][c]) = "gemm_int8.cc";
                runtime<ratio>(k[r][c]) = 0.95;
                location<kernel>(k[r][c]) = tile((r & 1) ? GEMM_NT - 1 - c : c, r);
            }
            connect<stream>(in[r], k[r][0].in[0]);
            for (int c = 0; c + 1 < GEMM_NT; c++) {
                connect<stream> d(k[r][c].out[0], k[r][c + 1].in[0]);    /* data */
#if GEMM_FIFO_DEPTH > 0
                fifo_depth(d) = GEMM_FIFO_DEPTH;    /* slack between neighbours: a tile may lag its upstream by this many words */
#endif
                connect<cascade>(k[r][c].out[1], k[r][c + 1].in[1]);     /* results */
            }
            connect<stream>(k[r][GEMM_NT - 1].out[0], out[r]);
        }
    }
};
