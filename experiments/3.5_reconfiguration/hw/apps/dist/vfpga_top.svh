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

for (genvar i = 0; i < N_STRM_AXI / 2; i++) begin 

// HLS kernel for distance calculation
calc_distance_hls_ip inst_distance_calc (
    .s_axi_in1_TDATA        (axis_host_recv[i*2].tdata),
    .s_axi_in1_TKEEP        (axis_host_recv[i*2].tkeep),
    .s_axi_in1_TLAST        (axis_host_recv[i*2].tlast),
    .s_axi_in1_TSTRB        (0),
    .s_axi_in1_TVALID       (axis_host_recv[i*2].tvalid),
    .s_axi_in1_TREADY       (axis_host_recv[i*2].tready),

    .s_axi_in2_TDATA        (axis_host_recv[i*2+1].tdata),
    .s_axi_in2_TKEEP        (axis_host_recv[i*2+1].tkeep),
    .s_axi_in2_TLAST        (axis_host_recv[i*2+1].tlast),
    .s_axi_in2_TSTRB        (0),
    .s_axi_in2_TVALID       (axis_host_recv[i*2+1].tvalid),
    .s_axi_in2_TREADY       (axis_host_recv[i*2+1].tready),

    .m_axi_out1_TDATA        (axis_host_send[i*2].tdata),
    .m_axi_out1_TKEEP        (axis_host_send[i*2].tkeep),
    .m_axi_out1_TLAST        (axis_host_send[i*2].tlast),
    .m_axi_out1_TSTRB        (),
    .m_axi_out1_TVALID       (axis_host_send[i*2].tvalid),
    .m_axi_out1_TREADY       (axis_host_send[i*2].tready),

    .m_axi_out2_TDATA        (axis_host_send[i*2+1].tdata),
    .m_axi_out2_TKEEP        (axis_host_send[i*2+1].tkeep),
    .m_axi_out2_TLAST        (axis_host_send[i*2+1].tlast),
    .m_axi_out2_TSTRB        (),
    .m_axi_out2_TVALID       (axis_host_send[i*2+1].tvalid),
    .m_axi_out2_TREADY       (axis_host_send[i*2+1].tready),

    .ap_clk                 (aclk),
    .ap_rst_n               (aresetn)
);

end

// Tie-off unused signals to avoid synthesis problems
always_comb sq_rd.tie_off_m();
always_comb sq_wr.tie_off_m();
always_comb cq_rd.tie_off_s();
always_comb cq_wr.tie_off_s();
always_comb notify.tie_off_m();
always_comb axi_ctrl.tie_off_s();

// Debug ILA
ila_distance inst_ila_distance (
    .clk(aclk),                             // clock   
 
    .probe0(axis_host_recv[0].tvalid),      // 1
    .probe1(axis_host_recv[0].tready),      // 1
    .probe2(axis_host_recv[0].tlast),       // 1
    .probe3(axis_host_recv[0].tdata),       // 512

    .probe4(axis_host_recv[1].tvalid),      // 1
    .probe5(axis_host_recv[1].tready),      // 1
    .probe6(axis_host_recv[1].tlast),       // 1
    .probe7(axis_host_recv[1].tdata),       // 512

    .probe8(axis_host_send[0].tvalid),      // 1
    .probe9(axis_host_send[0].tready),      // 1
    .probe10(axis_host_send[0].tlast),      // 1
    .probe11(axis_host_send[0].tdata),      // 512

    .probe12(axis_host_send[1].tvalid),     // 1
    .probe13(axis_host_send[1].tready),     // 1
    .probe14(axis_host_send[1].tlast),      // 1
    .probe15(axis_host_send[1].tdata)       // 512
);
