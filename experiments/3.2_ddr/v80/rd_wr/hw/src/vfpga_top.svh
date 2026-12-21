/**
 * This file is part of the Coyote <https://github.com/fpgasystems/Coyote>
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

 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.

 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

// Target memory: card memory (DDR); DDR needs two card streams for full bandwidth.
// Host memory (PCIe RD/WR bars) is measured with the unmodified Coyote Example 7.

// Simple pipeline stages, buffering the input/output signals (not really needed, but nice to have for easier timing closure)
AXI4SR axis_in_int_0 (.*);
AXI4SR axis_in_int_1 (.*);
AXI4SR axis_out_int_0 (.*);
AXI4SR axis_out_int_1 (.*);
axisr_reg inst_reg_in_0  (.aclk(aclk), .aresetn(aresetn), .s_axis(axis_card_recv[0]), .m_axis(axis_in_int_0));
axisr_reg inst_reg_in_1  (.aclk(aclk), .aresetn(aresetn), .s_axis(axis_card_recv[1]), .m_axis(axis_in_int_1));
axisr_reg inst_reg_out_0 (.aclk(aclk), .aresetn(aresetn), .s_axis(axis_out_int_0), .m_axis(axis_card_send[0]));
axisr_reg inst_reg_out_1 (.aclk(aclk), .aresetn(aresetn), .s_axis(axis_out_int_1), .m_axis(axis_card_send[1]));
always_comb axis_host_recv[0].tie_off_s();
always_comb axis_host_send[0].tie_off_m();

// With two streams, 4 KiB requests alternate between them every 2^3 requests (32 KiB)
localparam integer ALERNATE_DEST_CNT_PWD = 3;

///////////////////////////////////////
//          BENCH CONTROL           //
/////////////////////////////////////
// Starting read/write operations
logic [1:0] bench_ctrl;
parameter integer START_RD = 0;
parameter integer START_WR = 1;

///////////////////////////////////////
//       COMMAND COMPLETION         //
/////////////////////////////////////
// Number of requested reads/writes; controlled by the user from software
// e.g., for latency we might do 1 and for throughput we might do 32
logic [31:0] bench_n_reps;

// Number of issued reads/writes
logic [31:0] bench_sent;

// Number of completed reads/writes
logic [31:0] bench_done;

// Asserted high when all the commands have been marked as completed
logic done_req;

///////////////////////////////////////
//         DATA COMPLETION          //
/////////////////////////////////////
// Number of incoming/outgoing AXI data streams; 
// e.g. for a message of size 4096 bytes, the valid from the AXI stream goes high eight times
// and for 32 transfers (bench_n_reps = 32) like that, there will be 256 beats
// Set from the software to avoid computing divsion on the FPGA
logic [63:0] bench_n_beats;

// Number of completed AXI beats per bus
logic [63:0] cnt_data_0;
logic [63:0] cnt_data_1;
// Asserted high when all the data has been processed for each bus
logic done_data_0;
logic done_data_1;

///////////////////////////////////////
//        READ/WRITE DATA           //
/////////////////////////////////////
// Buffer size in bytes
logic [LEN_BITS-1:0] bench_len;

// Virtual address of buffer to be read from / written to
logic [VADDR_BITS-1:0] bench_vaddr;

// Coyote thread ID (obtained in software from coyote_thread.getCtid())
logic [PID_BITS-1:0] bench_pid;

///////////////////////////////////////
//           FSM & TIMING           //
/////////////////////////////////////
// In this example, reads and writes are de-coupled;
// That is, we either read bench_n_reps time from the buffer at bench_vaddr of size bench_len
// OR we write to the buffer of size bench_len at bench_vaddr; bench_n_reps times 
logic [1:0] state_C;
typedef enum logic[1:0]  {ST_IDLE, ST_READ, ST_WRITE} state_t;

// State of which dest is currently being requested
// Accesses are manually interleaved for performance
logic [4:0]            dest_axi_C; // alternate AXI engines
logic [VADDR_BITS-1:0] cur_vaddr;
logic [LEN_BITS-1:0]   cur_len;
logic [63:0]           n_requests; // 1 request = 4K, so ceil(len / 4K) * n_reps
logic [63:0]           n_beats_0;
logic [63:0]           n_beats_1;

logic                  cq_received;

// Clock cycle counter; used for meausuring the time taken to complete bench_n_reps read/write requests
logic [63:0] bench_timer;

// The values above are set from the software and propagated to the FPGA via PCIe and XDMA (UltraScale+) / QDMA (Versal) in a AXI Lite interface
// The helper module parses the AXI interface to the target signals
perf_fpga_axi_ctrl_parser inst_axi_ctrl_parser (
    .aclk(aclk),
    .aresetn(aresetn),
    .axi_ctrl(axi_ctrl),
    .bench_ctrl(bench_ctrl),
    .bench_done(bench_done),
    .bench_timer(bench_timer),
    .bench_pid(bench_pid),
    .bench_vaddr(bench_vaddr),
    .bench_len(bench_len),
    .bench_n_reps(bench_n_reps),
    .bench_n_beats(bench_n_beats)
);

// State-machine transition and counters
always_ff @(posedge aclk) begin
    if(aresetn == 1'b0) begin
        state_C <= ST_IDLE;
        cnt_data_0 <= 0;
        cnt_data_1 <= 0;
        bench_sent <= 0;

        done_req <= 1'b0;
        done_data_0 <= 1'b0;
        done_data_1 <= 1'b0;

        dest_axi_C <= 0;
        cur_vaddr  <= 0;
        cur_len    <= 0;
        n_requests <= 0;
        n_beats_0  <= 0;
        n_beats_1  <= 0;

        bench_done <= 0;
        bench_timer <= 'X;
        cq_received <= 0;
    end 
    else begin
        case(state_C) 
            ST_IDLE: begin
                // Transition to next state if user triggered benchmark start
                state_C <= bench_ctrl[START_RD] ? ST_READ : 
                           bench_ctrl[START_WR] ? ST_WRITE : ST_IDLE;

                // Reset signals for new benchmark
                cnt_data_0 <= 0;
                cnt_data_1 <= 0;
                bench_sent <= 0;

                done_req <= 1'b0;
                done_data_0 <= 1'b0;
                done_data_1 <= (bench_len <= (4096 << ALERNATE_DEST_CNT_PWD)) ? 1'b1 : 1'b0;

                dest_axi_C <= 0;
                cur_vaddr  <= bench_vaddr;
                cur_len    <= bench_len;
                n_requests <= ((bench_len >> 12) + (|bench_len[11:0])) * bench_n_reps;
                n_beats_0  <= (((bench_len >> (13+ALERNATE_DEST_CNT_PWD)) << (6+ALERNATE_DEST_CNT_PWD)) + (bench_len[12+ALERNATE_DEST_CNT_PWD] ? (64 << ALERNATE_DEST_CNT_PWD) : bench_len[11+ALERNATE_DEST_CNT_PWD:6])) * bench_n_reps;
                n_beats_1  <= (((bench_len >> (13+ALERNATE_DEST_CNT_PWD)) << (6+ALERNATE_DEST_CNT_PWD)) + (bench_len[12+ALERNATE_DEST_CNT_PWD] ? bench_len[11+ALERNATE_DEST_CNT_PWD:6] : 0)) * bench_n_reps;
            end
            ST_READ: begin
                // Request counter and completion
                bench_sent <= (sq_rd.valid && sq_rd.ready) ? bench_sent + 1 : bench_sent;
                done_req <= ((bench_sent == n_requests - 1) && sq_rd.ready) ? 1'b1 : done_req;
                dest_axi_C <= (sq_rd.valid && sq_rd.ready) ? ((cur_len <= 4096) ? 0 : dest_axi_C + 1) : dest_axi_C;
                cur_vaddr <= (sq_rd.valid && sq_rd.ready) ? ((cur_len <= 4096) ? bench_vaddr : cur_vaddr + 4096) : cur_vaddr;
                cur_len   <= (sq_rd.valid && sq_rd.ready) ? ((cur_len <= 4096) ? bench_len : cur_len - 4096) : cur_len;

                // Data counter and completion
                cnt_data_0 <= (axis_in_int_0.tvalid && axis_in_int_0.tready) ? cnt_data_0 + 1 : cnt_data_0;
                done_data_0 <= ((cnt_data_0 == n_beats_0 - 1) && axis_in_int_0.tvalid) ? 1'b1 : done_data_0;
                cnt_data_1 <= (axis_in_int_1.tvalid && axis_in_int_1.tready) ? cnt_data_1 + 1 : cnt_data_1;
                done_data_1 <= ((cnt_data_1 == n_beats_1 - 1) && axis_in_int_1.tvalid) ? 1'b1 : done_data_1;

                // Transition back to IDLE if complete; otherwise continue reading
                state_C <= (done_req && done_data_0 && done_data_1) ? ST_IDLE : ST_READ;
            end
            ST_WRITE: begin
                // Request counter and completion
                bench_sent <= (sq_wr.valid && sq_wr.ready) ? bench_sent + 1 : bench_sent;
                done_req <= ((bench_sent == n_requests - 1) && sq_wr.ready) ? 1'b1 : done_req;
                dest_axi_C <= (sq_wr.valid && sq_wr.ready) ? ((cur_len <= 4096) ? 0 : dest_axi_C + 1) : dest_axi_C;
                cur_vaddr <= (sq_wr.valid && sq_wr.ready) ? ((cur_len <= 4096) ? bench_vaddr : cur_vaddr + 4096) : cur_vaddr;
                cur_len   <= (sq_wr.valid && sq_wr.ready) ? ((cur_len <= 4096) ? bench_len : cur_len - 4096) : cur_len;

                // Data counter and completion
                cnt_data_0 <= (axis_out_int_0.tvalid && axis_out_int_0.tready) ? cnt_data_0 + 1 : cnt_data_0;
                done_data_0 <= ((cnt_data_0 == n_beats_0 - 1) && axis_out_int_0.tready) ? 1'b1 : done_data_0;
                cnt_data_1 <= (axis_out_int_1.tvalid && axis_out_int_1.tready) ? cnt_data_1 + 1 : cnt_data_1;
                done_data_1 <= ((cnt_data_1 == n_beats_1 - 1) && axis_out_int_1.tready) ? 1'b1 : done_data_1;

                // Transition back to IDLE if complete; otherwise continue writing
                state_C <= (done_req && done_data_0 && done_data_1) ? ST_IDLE : ST_WRITE;
            end
        endcase

        cq_received <= (bench_ctrl[START_RD] || bench_ctrl[START_WR]) ? 0 : 
                      (cq_rd.valid || cq_wr.valid) ? 1 : cq_received;

        // If the benchmark has just been triggered; set the register to 0; otherwise set to 1 when 
        // we get the completion
        bench_done <= (bench_ctrl[START_RD] || bench_ctrl[START_WR]) ? 0 : 
                      (cq_received && (state_C == ST_IDLE)) ? 1 : bench_done;
                      

        // Increment the timer until the benchmark run is done
        bench_timer <= (bench_ctrl[START_RD] || bench_ctrl[START_WR]) ? 0 :
                        bench_done ? bench_timer : bench_timer + 1;

    end
end

always_comb begin
    ///////////////////////////////
    //          READS           //
    /////////////////////////////
    // Requests
    sq_rd.data = 0;
    sq_rd.data.last = bench_sent == n_requests - 1;
    sq_rd.data.pid = bench_pid;
    sq_rd.data.len = cur_len > 4096 ? 4096 : cur_len;
    sq_rd.data.vaddr = cur_vaddr;
    sq_rd.data.dest = dest_axi_C[ALERNATE_DEST_CNT_PWD];
    sq_rd.data.strm = STRM_CARD;
    sq_rd.data.opcode = LOCAL_READ;
    sq_rd.valid = (state_C == ST_READ) && ~done_req;

    cq_rd.ready = 1'b1;

    // Data
    axis_in_int_0.tready = (state_C == ST_READ) && ~done_data_0;
    axis_in_int_1.tready = (state_C == ST_READ) && ~done_data_1;

    ///////////////////////////////
    //          WRITES          //
    /////////////////////////////
    // Requests
    sq_wr.data = 0;
    sq_wr.data.last = bench_sent == n_requests - 1;
    sq_wr.data.pid = bench_pid;
    sq_wr.data.len = cur_len > 4096 ? 4096 : cur_len;
    sq_wr.data.vaddr = cur_vaddr;
    sq_wr.data.dest = dest_axi_C[ALERNATE_DEST_CNT_PWD];
    sq_wr.data.strm = STRM_CARD;
    sq_wr.data.opcode = LOCAL_WRITE;
    sq_wr.valid = (state_C == ST_WRITE) && ~done_req;

    cq_wr.ready = 1'b1;

    // Data
    axis_out_int_0.tdata = cnt_data_0 + 1;
    axis_out_int_0.tkeep = ~0;
    axis_out_int_0.tid   = 0;
    axis_out_int_0.tlast = cnt_data_0 == n_beats_0 - 1;
    axis_out_int_0.tvalid = (state_C == ST_WRITE) && ~done_data_0;

    axis_out_int_1.tdata = cnt_data_1 + 1;
    axis_out_int_1.tkeep = ~0;
    axis_out_int_1.tid   = 0;
    axis_out_int_1.tlast = cnt_data_1 == n_beats_1 - 1;
    axis_out_int_1.tvalid = (state_C == ST_WRITE) && ~done_data_1;
end

// Tie off unused interfaces
always_comb notify.tie_off_m();
