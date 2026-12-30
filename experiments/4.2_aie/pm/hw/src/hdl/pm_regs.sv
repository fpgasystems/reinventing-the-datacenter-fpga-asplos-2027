import lynxTypes::*;

/**
 * @brief Registers of the pattern matching, which also start pm_pack for a run
 *
 *  0 (W) : SSD beats of 512 bits of the run; starts pm_pack and clears the counters
 *    (R) : 1 while pm_pack runs
 *  1 (W) : Beats of 512 bits per write request of SSDs
 *  2 (R) : Words of 128 bits sent to the AI Engine since the start
 *  3 (R) : Words of 128 bits received from the AI Engine since the start
 *  4 (R) : Clock cycles from the first word sent until the last word received
 */
module pm_regs (
  input  logic                    aclk,
  input  logic                    aresetn,

  AXI4L.s                         axi_ctrl,

  output logic [31:0]             n_beats,
  output logic [31:0]             req_beats,

  // ap_ctrl_hs of pm_pack
  output logic                    ap_start,
  input  logic                    ap_ready,
  input  logic                    ap_done,

  // Transfers of the AI Engine streams
  input  logic                    sent,
  input  logic                    received
);

localparam integer ADDR_LSB = $clog2(AXIL_DATA_BITS/8);

logic start, running, counting;
logic [63:0] n_sent, n_received, t, cycles;

// Writes; the software only does full writes of 64 bits
wire wr_en = axi_ctrl.awvalid && axi_ctrl.wvalid && !axi_ctrl.bvalid;
wire [3:0] wr_reg = axi_ctrl.awaddr[ADDR_LSB+:4];

assign axi_ctrl.awready = wr_en;
assign axi_ctrl.wready = wr_en;
assign axi_ctrl.bresp = 2'b00;

always_ff @(posedge aclk) begin
  if (aresetn == 1'b0) begin
    axi_ctrl.bvalid <= 1'b0;
    start <= 1'b0;
  end
  else begin
    axi_ctrl.bvalid <= wr_en || (axi_ctrl.bvalid && !axi_ctrl.bready);
    start <= wr_en && wr_reg == 0;
  end

  if (wr_en) begin
    case (wr_reg)
      0: n_beats <= axi_ctrl.wdata;
      1: req_beats <= axi_ctrl.wdata;
      default: ;
    endcase
  end
end

// pm_pack and the counters
always_ff @(posedge aclk) begin
  if (aresetn == 1'b0) begin
    ap_start <= 1'b0;
    running <= 1'b0;
  end
  else begin
    ap_start <= start || (ap_start && !ap_ready);
    running <= start || (running && !ap_done);
  end

  if (start) begin
    counting <= 1'b0;
    n_sent <= 0;
    n_received <= 0;
    t <= 0;
    cycles <= 0;
  end
  else begin
    counting <= counting || sent;
    n_sent <= n_sent + sent;
    n_received <= n_received + received;
    t <= t + (counting || sent);
    if (received) cycles <= t + 1;
  end
end

// Reads
wire rd_en = axi_ctrl.arvalid && !axi_ctrl.rvalid;
wire [3:0] rd_reg = axi_ctrl.araddr[ADDR_LSB+:4];

assign axi_ctrl.arready = rd_en;
assign axi_ctrl.rresp = 2'b00;

always_ff @(posedge aclk) begin
  if (aresetn == 1'b0) begin
    axi_ctrl.rvalid <= 1'b0;
  end
  else begin
    axi_ctrl.rvalid <= rd_en || (axi_ctrl.rvalid && !axi_ctrl.rready);
  end

  if (rd_en) begin
    case (rd_reg)
      0: axi_ctrl.rdata <= running || start;
      2: axi_ctrl.rdata <= n_sent;
      3: axi_ctrl.rdata <= n_received;
      4: axi_ctrl.rdata <= cycles;
      default: axi_ctrl.rdata <= 0;
    endcase
  end
end

endmodule
