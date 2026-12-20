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

import lynxTypes::*;

/////////////////////////////////////////////////////////
//               CONSTANT ENCRYPTION KEY              //
///////////////////////////////////////////////////////
// Set encryption key slightly after reset
localparam logic [127:0] AES_KEY = 128'h0f1571c947d9e8590cb7add6af7f6798;

logic [127:0] key;
logic         key_valid;
logic [2:0]   key_init_cnt;

assign key = AES_KEY;

always_ff @(posedge aclk) begin
    if (!aresetn) begin
        key_init_cnt <= '0;
        key_valid    <= 1'b0;
    end else begin
        key_valid <= 1'b0;
        if (key_init_cnt != 3'd5) begin
            key_init_cnt <= key_init_cnt + 1'b1;
            if (key_init_cnt == 3'd4)
                key_valid <= 1'b1;
        end
    end
end

/////////////////////////////////////////////////////////
//               ENCRYPTION MODULE                    //
///////////////////////////////////////////////////////
for (genvar i = 0; i < N_STRM_AXI; i++) begin 
    
    // AES module instantiation
    aes_top #(
        .NPAR(AXI_DATA_BITS / 128)
    ) inst_aes_top (
        .clk(aclk),
        .reset_n(aresetn),
        .stall(~axis_host_send[i].tready),

        .key_in(key),         
        .keyVal_in(key_valid),
        .keyVal_out(),

        .data_in(axis_host_recv[i].tdata),
        .dVal_in(axis_host_recv[i].tvalid),
        .keep_in(axis_host_recv[i].tkeep),
        .last_in(axis_host_recv[i].tlast),
        .id_in(axis_host_recv[i].tid),

        .data_out(axis_host_send[i].tdata),
        .dVal_out(axis_host_send[i].tvalid),
        .keep_out(axis_host_send[i].tkeep),
        .last_out(axis_host_send[i].tlast),
        .id_out(axis_host_send[i].tid)
    );

    assign axis_host_recv[i].tready = axis_host_send[i].tready;

end

// Tie-off unused signals
always_comb axi_ctrl.tie_off_s();
always_comb notify.tie_off_m();
always_comb sq_rd.tie_off_m();
always_comb sq_wr.tie_off_m();
always_comb cq_rd.tie_off_s();
always_comb cq_wr.tie_off_s();