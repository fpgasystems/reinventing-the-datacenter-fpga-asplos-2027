/*
 * This file is part of the Coyote <https://github.com/fpgasystems/Coyote>
 *
 * MIT Licence
 * Copyright (c) 2025, Systems Group, ETH Zurich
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

`timescale 1ns / 1ps

import lynxTypes::*;

`include "axi_macros.svh"

module perf_hbm_read (
    AXI4SR.s        axis_recv,
    AXI4SR.m        axis_send,

    input  logic    aclk,
    input  logic    aresetn
);

// Simple logic to make sure tvalid, tready and tdata aren't optimized away (for realistic resource/timing analysis)
(* KEEP = "true", DONT_TOUCH = "true" *) logic val;
(* KEEP = "true", DONT_TOUCH = "true" *) logic[31:0] cnt;

always_ff @(posedge aclk) begin
    if (aresetn == 1'b0) begin
        cnt <= 32'd0;
        val <= 1'b0;
    end else begin
        if (axis_recv.tready && axis_recv.tvalid) begin
            cnt <= cnt + 1'b1;
            val <= ^(axis_recv.tdata);
        end
    end
end

// Always ready to accept new data to ensure benchmark doesn't stall
assign axis_recv.tready = 1'b1;

// Tie off write signals
always_comb axis_send.tie_off_m();

endmodule