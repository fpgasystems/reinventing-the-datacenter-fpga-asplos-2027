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
 * HBM read benchmark — FPGA-driven stride sweep.
 *
 * The vFPGA issues n_reps LOCAL_READ requests to HBM (STRM_CARD).
 * Request i reads from:  base_vaddr + i * stride_bytes
 * Each request has size: req_size bytes
 *
 * Up to N_OUTSTANDING (=64) requests are in-flight simultaneously.
 * Incoming data is sunk here — it is never forwarded to the host.
 *
 * The timer runs from START until the last data beat is consumed,
 * giving the true end-to-end HBM read throughput independent of any
 * software-loop overhead.
 *
 * SW register map (see perf_fpga_axi_ctrl_parser.sv):
 *   0 CTRL     write 1 → start
 *   1 DONE     reads 1 when complete
 *   2 TIMER    64-bit cycle count
 *   3 VADDR    base HBM virtual address
 *   4 STRIDE   stride between consecutive request addresses (bytes)
 *   5 PID      Coyote thread ID
 *   6 N_REPS   total number of requests
 *   7 N_BEATS  total AXI data beats = n_reps × (req_size / 64)
 *   8 REQ_SIZE individual request size in bytes
 */

// ── Data path ─────────────────────────────────────────────────────────────────
// Pipeline register on incoming HBM data stream for timing closure
AXI4SR axis_in_int (.*);
axisr_reg inst_reg_in (.aclk(aclk), .aresetn(aresetn),
                       .s_axis(axis_card_recv[0]), .m_axis(axis_in_int));

// ── Control signals ───────────────────────────────────────────────────────────
logic [1:0]            bench_ctrl;
localparam integer     START_RD = 0;

logic [31:0]           bench_n_reps;
logic [31:0]           bench_sent;
logic [31:0]           bench_done;

logic                  done_req;   // all requests issued
logic                  done_data;  // all data beats received

logic [63:0]           bench_n_beats;
logic [63:0]           cnt_data;

logic [VADDR_BITS-1:0] bench_vaddr;
logic [VADDR_BITS-1:0] bench_stride;
logic [LEN_BITS-1:0]   bench_req_size;
logic [PID_BITS-1:0]   bench_pid;
logic [63:0]           bench_timer;

// ── Address accumulator ───────────────────────────────────────────────────────
// Avoids a large multiplier: current_addr += bench_stride each accepted request
logic [VADDR_BITS-1:0] current_addr;

always_ff @(posedge aclk) begin
    if (!aresetn)
        current_addr <= '0;
    else if (bench_ctrl[START_RD])
        current_addr <= bench_vaddr;            // latch base address at start pulse
    else if (sq_rd.valid && sq_rd.ready)
        current_addr <= current_addr + bench_stride;  // advance per accepted request
end

// ── CSR parser ────────────────────────────────────────────────────────────────
perf_fpga_axi_ctrl_parser inst_axi_ctrl_parser (
    .aclk(aclk), .aresetn(aresetn), .axi_ctrl(axi_ctrl),
    .bench_ctrl(bench_ctrl),
    .bench_done(bench_done),
    .bench_timer(bench_timer),
    .bench_vaddr(bench_vaddr),
    .bench_stride(bench_stride),
    .bench_pid(bench_pid),
    .bench_n_reps(bench_n_reps),
    .bench_n_beats(bench_n_beats),
    .bench_req_size(bench_req_size)
);

// ── FSM ───────────────────────────────────────────────────────────────────────
typedef enum logic [0:0] {ST_IDLE, ST_READ} state_t;
state_t state_C;

always_ff @(posedge aclk) begin
    if (!aresetn) begin
        state_C    <= ST_IDLE;
        bench_sent <= '0;
        cnt_data   <= '0;
        done_req   <= 1'b0;
        done_data  <= 1'b0;
        bench_done <= '0;
        bench_timer <= '0;
    end else begin
        case (state_C)
            ST_IDLE: begin
                if (bench_ctrl[START_RD]) state_C <= ST_READ;
                bench_sent <= '0;
                cnt_data   <= '0;
                done_req   <= 1'b0;
                done_data  <= 1'b0;
            end

            ST_READ: begin
                // Request issue counter
                if (sq_rd.valid && sq_rd.ready)
                    bench_sent <= bench_sent + 1;
                if ((bench_sent == bench_n_reps - 1) && sq_rd.ready)
                    done_req <= 1'b1;

                // Data beat counter — count every beat consumed from HBM
                if (axis_in_int.tvalid && axis_in_int.tready)
                    cnt_data <= cnt_data + 1;
                if ((cnt_data == bench_n_beats - 1) && axis_in_int.tvalid && axis_in_int.tready)
                    done_data <= 1'b1;

                // Return to idle when both requests and data are complete
                if (done_req && done_data) state_C <= ST_IDLE;
            end
        endcase

        // bench_done: cleared at start, set when last data beat arrives
        // The timer stops simultaneously, capturing true end-to-end latency.
        bench_done <= bench_ctrl[START_RD] ? '0 :
                      done_data            ? 32'd1 : bench_done;

        // Timer: runs from start, freezes when done
        bench_timer <= bench_ctrl[START_RD] ? '0 :
                       bench_done           ? bench_timer : bench_timer + 1;
    end
end

// ── Combinational outputs ─────────────────────────────────────────────────────
always_comb begin
    // Read request to HBM (STRM_CARD)
    sq_rd.data        = '0;
    sq_rd.data.last   = (bench_sent == bench_n_reps - 1);
    sq_rd.data.pid    = bench_pid;
    sq_rd.data.len    = bench_req_size;
    sq_rd.data.vaddr  = current_addr;
    sq_rd.data.strm   = STRM_CARD;
    sq_rd.data.opcode = LOCAL_READ;
    sq_rd.valid       = (state_C == ST_READ) && ~done_req;

    // Always accept completions
    cq_rd.ready = 1'b1;

    // Sink incoming HBM data — assert tready whenever we're running
    axis_in_int.tready = (state_C == ST_READ) && ~done_data;
end

// ── Tie off unused interfaces ─────────────────────────────────────────────────
always_comb begin
    sq_wr.data  = '0;
    sq_wr.valid = 1'b0;
    cq_wr.ready = 1'b1;
    notify.tie_off_m();
    axis_host_recv[0].tie_off_s();
    axis_host_send[0].tie_off_m();
    axis_card_send[0].tie_off_m();
end
