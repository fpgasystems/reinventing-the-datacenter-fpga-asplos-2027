/**
 * This file is part of Coyote <https://github.com/fpgasystems/Coyote>
 *
 * MIT Licence
 * Copyright (c) 2026, Systems Group, ETH Zurich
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

/**
 * HBM read benchmark — AXI-Lite control register file.
 *
 * Register map (each slot is AXIL_DATA_BITS wide, byte-addressed):
 *   0  CTRL_REG     (W1S)  bit[0] = start read
 *   1  DONE_REG     (RO)   non-zero when all data beats received
 *   2  TIMER_REG    (RO)   64-bit cycle count, stops at last data beat
 *   3  VADDR_REG    (WR)   base HBM virtual address (from getMem())
 *   4  STRIDE_REG   (WR)   bytes between consecutive request addresses
 *   5  PID_REG      (WR)   Coyote thread ID
 *   6  N_REPS_REG   (WR)   total number of read requests to issue
 *   7  N_BEATS_REG  (WR)   total AXI data beats (n_reps × req_size / 64)
 *   8  REQ_SIZE_REG (WR)   individual request size in bytes (sq_rd.data.len)
 */

import lynxTypes::*;

module perf_fpga_axi_ctrl_parser (
    input  logic                        aclk,
    input  logic                        aresetn,

    AXI4L.s                             axi_ctrl,

    output logic [1:0]                  bench_ctrl,
    input  logic [31:0]                 bench_done,
    input  logic [63:0]                 bench_timer,
    output logic [VADDR_BITS-1:0]       bench_vaddr,
    output logic [VADDR_BITS-1:0]       bench_stride,
    output logic [PID_BITS-1:0]         bench_pid,
    output logic [31:0]                 bench_n_reps,
    output logic [63:0]                 bench_n_beats,
    output logic [LEN_BITS-1:0]         bench_req_size
);

localparam integer N_REGS    = 9;
localparam integer ADDR_MSB  = $clog2(N_REGS);
localparam integer ADDR_LSB  = $clog2(AXIL_DATA_BITS/8);
localparam integer AXI_ADDR_BITS = ADDR_LSB + ADDR_MSB;

localparam integer CTRL_REG     = 0;
localparam integer DONE_REG     = 1;
localparam integer TIMER_REG    = 2;
localparam integer VADDR_REG    = 3;
localparam integer STRIDE_REG   = 4;
localparam integer PID_REG      = 5;
localparam integer N_REPS_REG   = 6;
localparam integer N_BEATS_REG  = 7;
localparam integer REQ_SIZE_REG = 8;

logic [AXI_ADDR_BITS-1:0] axi_awaddr, axi_araddr;
logic axi_awready, axi_arready, axi_bvalid, axi_wready, axi_rvalid;
logic [1:0] axi_bresp, axi_rresp;
logic [AXIL_DATA_BITS-1:0] axi_rdata;
logic aw_en;

logic [N_REGS-1:0][AXIL_DATA_BITS-1:0] ctrl_reg;
logic ctrl_reg_rden, ctrl_reg_wren;

// ── Write path ────────────────────────────────────────────────────────────────

assign ctrl_reg_wren = axi_wready && axi_ctrl.wvalid && axi_awready && axi_ctrl.awvalid;

always_ff @(posedge aclk) begin
    if (!aresetn) begin
        ctrl_reg <= '0;
    end else begin
        ctrl_reg[CTRL_REG] <= '0;  // W1S: self-clear

        if (ctrl_reg_wren) begin
            case (axi_awaddr[ADDR_LSB+:ADDR_MSB])
                CTRL_REG:
                    for (int i = 0; i < AXIL_DATA_BITS/8; i++)
                        if (axi_ctrl.wstrb[i]) ctrl_reg[CTRL_REG][(i*8)+:8] <= axi_ctrl.wdata[(i*8)+:8];
                VADDR_REG:
                    for (int i = 0; i < AXIL_DATA_BITS/8; i++)
                        if (axi_ctrl.wstrb[i]) ctrl_reg[VADDR_REG][(i*8)+:8] <= axi_ctrl.wdata[(i*8)+:8];
                STRIDE_REG:
                    for (int i = 0; i < AXIL_DATA_BITS/8; i++)
                        if (axi_ctrl.wstrb[i]) ctrl_reg[STRIDE_REG][(i*8)+:8] <= axi_ctrl.wdata[(i*8)+:8];
                PID_REG:
                    for (int i = 0; i < AXIL_DATA_BITS/8; i++)
                        if (axi_ctrl.wstrb[i]) ctrl_reg[PID_REG][(i*8)+:8] <= axi_ctrl.wdata[(i*8)+:8];
                N_REPS_REG:
                    for (int i = 0; i < AXIL_DATA_BITS/8; i++)
                        if (axi_ctrl.wstrb[i]) ctrl_reg[N_REPS_REG][(i*8)+:8] <= axi_ctrl.wdata[(i*8)+:8];
                N_BEATS_REG:
                    for (int i = 0; i < AXIL_DATA_BITS/8; i++)
                        if (axi_ctrl.wstrb[i]) ctrl_reg[N_BEATS_REG][(i*8)+:8] <= axi_ctrl.wdata[(i*8)+:8];
                REQ_SIZE_REG:
                    for (int i = 0; i < AXIL_DATA_BITS/8; i++)
                        if (axi_ctrl.wstrb[i]) ctrl_reg[REQ_SIZE_REG][(i*8)+:8] <= axi_ctrl.wdata[(i*8)+:8];
                default: ;
            endcase
        end
    end
end

// ── Read path ─────────────────────────────────────────────────────────────────

assign ctrl_reg_rden = axi_arready & axi_ctrl.arvalid & ~axi_rvalid;

always_ff @(posedge aclk) begin
    if (!aresetn) begin
        axi_rdata <= '0;
    end else if (ctrl_reg_rden) begin
        axi_rdata <= '0;
        case (axi_araddr[ADDR_LSB+:ADDR_MSB])
            DONE_REG:   axi_rdata[31:0] <= bench_done;
            TIMER_REG:  axi_rdata       <= bench_timer;
            default: ;
        endcase
    end
end

// ── Output assignments ────────────────────────────────────────────────────────

always_comb begin
    bench_ctrl     = ctrl_reg[CTRL_REG][1:0];
    bench_vaddr    = ctrl_reg[VADDR_REG][VADDR_BITS-1:0];
    bench_stride   = ctrl_reg[STRIDE_REG][VADDR_BITS-1:0];
    bench_pid      = ctrl_reg[PID_REG][PID_BITS-1:0];
    bench_n_reps   = ctrl_reg[N_REPS_REG][31:0];
    bench_n_beats  = ctrl_reg[N_BEATS_REG];
    bench_req_size = ctrl_reg[REQ_SIZE_REG][LEN_BITS-1:0];
end

// ── Standard AXI-Lite handshake (not to be modified) ─────────────────────────

assign axi_ctrl.awready = axi_awready;
assign axi_ctrl.arready = axi_arready;
assign axi_ctrl.bresp   = axi_bresp;
assign axi_ctrl.bvalid  = axi_bvalid;
assign axi_ctrl.wready  = axi_wready;
assign axi_ctrl.rdata   = axi_rdata;
assign axi_ctrl.rresp   = axi_rresp;
assign axi_ctrl.rvalid  = axi_rvalid;

always_ff @(posedge aclk) begin
    if (!aresetn) begin
        axi_awready <= 1'b0; axi_awaddr <= '0; aw_en <= 1'b1;
    end else begin
        if (~axi_awready && axi_ctrl.awvalid && axi_ctrl.wvalid && aw_en) begin
            axi_awready <= 1'b1; aw_en <= 1'b0; axi_awaddr <= axi_ctrl.awaddr;
        end else if (axi_ctrl.bready && axi_bvalid) begin
            aw_en <= 1'b1; axi_awready <= 1'b0;
        end else begin
            axi_awready <= 1'b0;
        end
    end
end

always_ff @(posedge aclk) begin
    if (!aresetn) begin
        axi_arready <= 1'b0; axi_araddr <= '0;
    end else begin
        if (~axi_arready && axi_ctrl.arvalid) begin
            axi_arready <= 1'b1; axi_araddr <= axi_ctrl.araddr;
        end else begin
            axi_arready <= 1'b0;
        end
    end
end

always_ff @(posedge aclk) begin
    if (!aresetn) begin
        axi_bvalid <= 1'b0; axi_bresp <= 2'b0;
    end else begin
        if (axi_awready && axi_ctrl.awvalid && ~axi_bvalid && axi_wready && axi_ctrl.wvalid) begin
            axi_bvalid <= 1'b1; axi_bresp <= 2'b0;
        end else if (axi_ctrl.bready && axi_bvalid) begin
            axi_bvalid <= 1'b0;
        end
    end
end

always_ff @(posedge aclk) begin
    if (!aresetn) begin
        axi_wready <= 1'b0;
    end else begin
        if (~axi_wready && axi_ctrl.wvalid && axi_ctrl.awvalid && aw_en)
            axi_wready <= 1'b1;
        else
            axi_wready <= 1'b0;
    end
end

always_ff @(posedge aclk) begin
    if (!aresetn) begin
        axi_rvalid <= 1'b0; axi_rresp <= 2'b0;
    end else begin
        if (axi_arready && axi_ctrl.arvalid && ~axi_rvalid) begin
            axi_rvalid <= 1'b1; axi_rresp <= 2'b0;
        end else if (axi_rvalid && axi_ctrl.rready) begin
            axi_rvalid <= 1'b0;
        end
    end
end

endmodule
