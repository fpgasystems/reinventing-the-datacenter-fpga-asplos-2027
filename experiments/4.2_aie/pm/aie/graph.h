// Sliding-window pattern matching (gpu/swpm.cu) as the graph of a Coyote vFPGA: one chain of all PM_NT tiles (pm_tile.h); Coyote
// (comp_aie.tcl) creates and places the PLIOs. in[0] -> tile 0 -> ... -> tile PM_NT - 1 on the stream, partial SSDs tile to tile on the
// cascade, and from the last tile the 8 lanes of each position, whose sum is its SSD, -> out[0]. The chain follows the cascade: west ->
// east in even rows, east -> west in odd rows, and one row up at each end.
#pragma once

#include <adf.h>
#include "pm_cfg.h"
#include "pm_tile.h"

#define PM_ROW(c) ((c) / PM_COLS)
#define PM_COL(c) ((PM_ROW(c) & 1) ? (PM_COLS - 1 - (c) % PM_COLS) : ((c) % PM_COLS))

class vfpga_graph : public adf::graph {
public:
    adf::port<adf::input> in[1];
    adf::port<adf::output> out[1];
    adf::kernel k[PM_NT];

    vfpga_graph() {
        using namespace adf;
        for (int c = 0; c < PM_NT; c++) {
            /* braces: the graph preprocessor expands create_object into several statements */
            if (c == 0) {
                k[c] = kernel::create_object<pm_first>(c);
            } else if (c == PM_NT - 1) {
                k[c] = kernel::create_object<pm_last>();
            } else {
                k[c] = kernel::create_object<pm_mid>(c);
            }
            source(k[c]) = "pm_tile.cc";
            runtime<ratio>(k[c]) = 0.95;
            location<kernel>(k[c]) = tile(PM_COL(c), PM_ROW(c));
        }
        connect<stream>(in[0], k[0].in[0]);
        for (int c = 0; c + 1 < PM_NT; c++) {
            connect<stream>(k[c].out[0], k[c + 1].in[0]);
            connect<cascade>(k[c].out[1], k[c + 1].in[1]);
        }
        connect<stream>(k[PM_NT - 1].out[0], out[0]);
    }
};
