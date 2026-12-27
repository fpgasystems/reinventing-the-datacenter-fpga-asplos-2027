import lynxTypes::*;

/**
 * @brief Registers of the GEMM, which also start its engines
 *
 *  0 (W)  : Number of GEMMs to run, i.e., how many times every engine starts
 *    (R)  : Engines that are not done; gemm_feed of chain i in bit i, gemm_pack in bit 16 + i
 *  1 (W)  : Input of a chain, words of 128 bits
 *  2 (W)  : Input of a chain, beats of 512 bits
 *  3 (W)  : Output of a chain, words of 128 bits
 *  4 (W)  : Output of a chain, beats of 512 bits
 *  5 (R)  : Clock cycles from the start until all engines were done
 *  8+ (R) : Words that chain i has sent to (bits [31:0]) and received from (bits [63:32]) the AI Engine since the start
 */
module gemm_regs #(
  parameter integer N_CHAINS = 8
) (
  input  logic                    aclk,
  input  logic                    aresetn,

  AXI4L.s                         axi_ctrl,

  output logic [31:0]             n_in_words,
  output logic [31:0]             n_in_beats,
  output logic [31:0]             n_out_words,
  output logic [31:0]             n_out_beats,

  // ap_ctrl_hs of the engines: gemm_feed of chain 0 to N_CHAINS-1, then gemm_pack
  output logic [2*N_CHAINS-1:0]   ap_start,
  input  logic [2*N_CHAINS-1:0]   ap_ready,

  // Transfers of the AI Engine streams
  input  logic [N_CHAINS-1:0]     sent,
  input  logic [N_CHAINS-1:0]     received
);

localparam integer ADDR_LSB = $clog2(AXIL_DATA_BITS/8);

logic start;
logic [15:0] n_start;
logic [2*N_CHAINS-1:0][15:0] n_left;
logic [N_CHAINS-1:0][31:0] n_sent, n_received;
logic [63:0] cycles;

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
      0: n_start <= axi_ctrl.wdata;
      1: n_in_words <= axi_ctrl.wdata;
      2: n_in_beats <= axi_ctrl.wdata;
      3: n_out_words <= axi_ctrl.wdata;
      4: n_out_beats <= axi_ctrl.wdata;
      default: ;
    endcase
  end
end

// Engines and counters
always_ff @(posedge aclk) begin
  for (int i = 0; i < 2*N_CHAINS; i++) begin
    if (aresetn == 1'b0) begin
      n_left[i] <= 0;
    end
    else begin
      n_left[i] <= n_left[i] + (start ? n_start : 0) - (ap_start[i] && ap_ready[i]);
    end
  end

  for (int i = 0; i < N_CHAINS; i++) begin
    n_sent[i] <= start ? 0 : n_sent[i] + sent[i];
    n_received[i] <= start ? 0 : n_received[i] + received[i];
  end
  cycles <= start ? 0 : cycles + (ap_start != 0);
end

always_comb begin
  for (int i = 0; i < 2*N_CHAINS; i++) begin
    ap_start[i] = n_left[i] != 0;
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
    axi_ctrl.rdata <= 0;

    if (rd_reg == 0) begin
      // The engines start one cycle after the write
      axi_ctrl.rdata[0+:N_CHAINS] <= ap_start[0+:N_CHAINS] | {N_CHAINS{start}};
      axi_ctrl.rdata[16+:N_CHAINS] <= ap_start[N_CHAINS+:N_CHAINS] | {N_CHAINS{start}};
    end
    else if (rd_reg == 5) begin
      axi_ctrl.rdata <= cycles;
    end

    for (int i = 0; i < N_CHAINS; i++) begin
      if (rd_reg == 8 + i) axi_ctrl.rdata <= {n_received[i], n_sent[i]};
    end
  end
end

endmodule
