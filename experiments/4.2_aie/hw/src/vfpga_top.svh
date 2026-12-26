// GEMM on the AI Engine. Chain i of the graph (aie/gemm) gets its part of A and B from card stream i and returns its part of C on it. The
// software requests the transfers of the card memory; the engines only convert between the two widths and count.
logic [31:0] n_in_words, n_in_beats, n_out_words, n_out_beats;
logic [2*N_AIE_AXI-1:0] ap_start, ap_ready;
logic [N_AIE_AXI-1:0] sent, received;

gemm_regs #(.N_CHAINS(N_AIE_AXI)) inst_regs (.*);

for (genvar i = 0; i < N_AIE_AXI; i++) begin
    gemm_feed_hls_ip inst_feed (
        .data_in_TDATA      (axis_card_recv[i].tdata),
        .data_in_TKEEP      (axis_card_recv[i].tkeep),
        .data_in_TSTRB      (axis_card_recv[i].tkeep),
        .data_in_TLAST      (axis_card_recv[i].tlast),
        .data_in_TVALID     (axis_card_recv[i].tvalid),
        .data_in_TREADY     (axis_card_recv[i].tready),

        .aie_in_TDATA       (axis_aie_send[i].tdata),
        .aie_in_TKEEP       (axis_aie_send[i].tkeep),
        .aie_in_TSTRB       (),
        .aie_in_TLAST       (axis_aie_send[i].tlast),
        .aie_in_TVALID      (axis_aie_send[i].tvalid),
        .aie_in_TREADY      (axis_aie_send[i].tready),

        .n_words            (n_in_words),
        .n_beats            (n_in_beats),

        .ap_start           (ap_start[i]),
        .ap_ready           (ap_ready[i]),
        .ap_done            (),
        .ap_idle            (),
        .ap_clk             (aclk),
        .ap_rst_n           (aresetn)
    );

    gemm_pack_hls_ip inst_pack (
        .aie_out_TDATA      (axis_aie_recv[i].tdata),
        .aie_out_TKEEP      (axis_aie_recv[i].tkeep),
        .aie_out_TSTRB      (axis_aie_recv[i].tkeep),
        .aie_out_TLAST      (axis_aie_recv[i].tlast),
        .aie_out_TVALID     (axis_aie_recv[i].tvalid),
        .aie_out_TREADY     (axis_aie_recv[i].tready),

        .data_out_TDATA     (axis_card_send[i].tdata),
        .data_out_TKEEP     (axis_card_send[i].tkeep),
        .data_out_TSTRB     (),
        .data_out_TLAST     (axis_card_send[i].tlast),
        .data_out_TVALID    (axis_card_send[i].tvalid),
        .data_out_TREADY    (axis_card_send[i].tready),

        .n_words            (n_out_words),
        .n_beats            (n_out_beats),

        .ap_start           (ap_start[N_AIE_AXI+i]),
        .ap_ready           (ap_ready[N_AIE_AXI+i]),
        .ap_done            (),
        .ap_idle            (),
        .ap_clk             (aclk),
        .ap_rst_n           (aresetn)
    );

    always_comb begin
        axis_card_send[i].tid = 0;
        sent[i] = axis_aie_send[i].tvalid && axis_aie_send[i].tready;
        received[i] = axis_aie_recv[i].tvalid && axis_aie_recv[i].tready;
    end
end

// Tie off unused interfaces
always_comb sq_rd.tie_off_m();
always_comb sq_wr.tie_off_m();
always_comb cq_rd.tie_off_s();
always_comb cq_wr.tie_off_s();
always_comb notify.tie_off_m();
always_comb axis_host_recv[0].tie_off_s();
always_comb axis_host_send[0].tie_off_m();
