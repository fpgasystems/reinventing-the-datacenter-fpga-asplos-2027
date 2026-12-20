/**
 * This file is part of Coyote <https://github.com/fpgasystems/Coyote>
 *
 * MIT Licence
 * Copyright (c) 2025-2026, Systems Group, ETH Zurich
 * All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

for (genvar i = 0; i < N_STRM_AXI; i++) begin

    hllsketch_16x32_hls_ip inst_hll (
        .s_axis_host_sink_TDATA     (axis_host_recv[i].tdata),
        .s_axis_host_sink_TKEEP     (axis_host_recv[i].tkeep),
        .s_axis_host_sink_TLAST     (axis_host_recv[i].tlast),
        .s_axis_host_sink_TID       (axis_host_recv[i].tid),
        .s_axis_host_sink_TSTRB     (0),
        .s_axis_host_sink_TVALID    (axis_host_recv[i].tvalid),
        .s_axis_host_sink_TREADY    (axis_host_recv[i].tready),

        .m_axis_host_src_TDATA      (axis_host_send[i].tdata),
        .m_axis_host_src_TKEEP      (axis_host_send[i].tkeep),
        .m_axis_host_src_TLAST      (axis_host_send[i].tlast),
        .m_axis_host_src_TID        (axis_host_send[i].tid),
        .m_axis_host_src_TSTRB      (),
        .m_axis_host_src_TVALID     (axis_host_send[i].tvalid),
        .m_axis_host_src_TREADY     (axis_host_send[i].tready),

        .ap_clk                     (aclk),
        .ap_rst_n                   (aresetn)
    );

end

// Tie-off unused interfaces
always_comb axi_ctrl.tie_off_s();
always_comb notify.tie_off_m();
always_comb sq_rd.tie_off_m();
always_comb sq_wr.tie_off_m();
always_comb cq_rd.tie_off_s();
always_comb cq_wr.tie_off_s();
