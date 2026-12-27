// The int32 GEMM as the graph of a Coyote vFPGA: the kernels and placement of opendpu's graph, but ports in[] and out[] instead of
// PLIOs; Coyote (comp_aie.tcl) creates and places the PLIOs. Stream r feeds chain r (AIE row r) and returns its results:
// in[r] -> tile 0 -> ... -> tile NT-1 (data: A chunk, then B^T); tile 0 -> ... -> tile NT-1 -> out[r] (results, column-major).
#pragma once

#include <adf.h>
#include "gemm_cfg.h"
#include "kernels.h"

#if GEMM_NT < 2
#error "a chain needs at least 2 tiles"
#endif

// Odd rows are placed east -> west (chain position c in column NT-1-c)
#define GEMM_COL(c, r) (((r) & 1) ? (GEMM_NT - 1 - (c)) : (c))

class vfpga_graph : public adf::graph {
public:
    adf::port<adf::input> in[GEMM_NCH];
    adf::port<adf::output> out[GEMM_NCH];
    adf::kernel k[GEMM_NCH][GEMM_NT];

    vfpga_graph() {
        using namespace adf;
        for (int r = 0; r < GEMM_NCH; r++) {
            for (int c = 0; c < GEMM_NT; c++) {
                /* braces: the graph preprocessor expands create_object into several statements */
                if (c == 0) {
                    k[r][c] = kernel::create_object<gemm_i32_first>(c, GEMM_NT);
                } else if (c == GEMM_NT - 1) {
                    k[r][c] = kernel::create_object<gemm_i32_last>(c, GEMM_NT);
                } else {
                    k[r][c] = kernel::create_object<gemm_i32_mid>(c, GEMM_NT);
                }
                source(k[r][c]) = "gemm_i32.cc";
                runtime<ratio>(k[r][c]) = 0.95;
                location<kernel>(k[r][c]) = tile(GEMM_COL(c, r), r);
            }
            /* data: in -> tile 0 -> tile 1 ...; results: tile 0 -> tile 1 ... -> out */
            connect<stream>(in[r], k[r][0].in[0]);
            connect<stream>(k[r][0].out[0], k[r][1].in[0]);
            connect<stream>(k[r][0].out[1], k[r][1].in[1]);
            for (int c = 1; c < GEMM_NT - 1; c++) {
                connect<stream>(k[r][c].out[0], k[r][c + 1].in[0]);
                connect<stream>(k[r][c].out[1], k[r][c + 1].in[1]);
            }
            connect<stream>(k[r][GEMM_NT - 1].out[0], out[r]);
        }
    }
};
