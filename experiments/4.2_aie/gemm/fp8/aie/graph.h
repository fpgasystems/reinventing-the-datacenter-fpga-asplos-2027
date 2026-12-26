// The fp8 GEMM as the graph of a Coyote vFPGA: the kernels and placement of opendpu's graph, but ports in[] and out[] instead of
// PLIOs; Coyote (comp_aie.tcl) creates and places the PLIOs. Stream r feeds chain r (AIE row r) and returns its results:
// in[r] -> tile 0 -> ... -> tile NT-1 on the data stream; results tile to tile on a second stream, last tile -> out[r].
#pragma once

#include <adf.h>
#include "gemm_fp8_cfg.h"
#include "kernels.h"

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
                if (GEMM_NT == 1) {
                    k[r][c] = kernel::create_object<GemmFp8Solo>(c);
                } else if (c == 0) {
                    k[r][c] = kernel::create_object<GemmFp8First>(c);
                } else if (c == GEMM_NT - 1) {
                    k[r][c] = kernel::create_object<GemmFp8Last>(c);
                } else {
                    k[r][c] = kernel::create_object<GemmFp8Mid>(c);
                }
                source(k[r][c]) = "gemm_fp8.cc";
                runtime<ratio>(k[r][c]) = 0.95;
                location<kernel>(k[r][c]) = tile((r & 1) ? GEMM_NT - 1 - c : c, r);
            }

            /* data: in -> tile 0 -> tile 1 -> ...; results: tile 0 -> ... -> last -> out */
            connect<stream>(in[r], k[r][0].in[0]);
            for (int c = 1; c < GEMM_NT; c++) {
                connect<stream>(k[r][c - 1].out[0], k[r][c].in[0]);   /* data forward */
                connect<stream>(k[r][c - 1].out[1], k[r][c].in[1]);   /* results */
            }
            /* result port of the last tile: port 0 when it has no data output */
            connect<stream>(k[r][GEMM_NT - 1].out[0], out[r]);
        }
    }
};
