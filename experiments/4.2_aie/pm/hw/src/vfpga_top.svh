// Sliding-window pattern matching on the AI Engine (../../aie). The stream of a run comes from host memory and goes to the graph, 512 to
// 128 bits; per position the graph returns the 8 lanes of its SSD, which pm_pack adds and writes to host memory. The software requests the
// transfers of host memory.
logic [31:0] n_beats, req_beats;
logic ap_start, ap_ready, ap_done;
logic sent, received;

pm_regs inst_regs (.*);

// Host stream (512 bits) -> AI Engine (128 bits), word k = bits [128 k + 127 : 128 k]
logic [511:0] in_beat;
logic [1:0] in_word;
logic in_valid;

always_ff @(posedge aclk) begin
    if (aresetn == 1'b0) begin
        in_valid <= 1'b0;
        in_word <= 0;
    end
    else if (axis_host_recv[0].tvalid && axis_host_recv[0].tready) begin
        in_valid <= 1'b1;
        in_word <= 0;
    end
    else if (in_valid && axis_aie_send[0].tready) begin
        in_valid <= in_word != 3;
        in_word <= in_word + 1;
    end

    if (axis_host_recv[0].tvalid && axis_host_recv[0].tready) in_beat <= axis_host_recv[0].tdata;
end

always_comb begin
    axis_host_recv[0].tready = !in_valid || (in_word == 3 && axis_aie_send[0].tready);
    axis_aie_send[0].tdata = in_beat[128 * in_word +: 128];
    axis_aie_send[0].tkeep = '1;
    axis_aie_send[0].tlast = 1'b0;
    axis_aie_send[0].tvalid = in_valid;
    sent = axis_aie_send[0].tvalid && axis_aie_send[0].tready;
    received = axis_aie_recv[0].tvalid && axis_aie_recv[0].tready;
end

// AI Engine (8 lanes per position) -> SSDs to host memory (512 bits), tlast at the end of every write request
pm_pack_hls_ip inst_pack (
    .aie_out_TDATA      (axis_aie_recv[0].tdata),
    .aie_out_TKEEP      (axis_aie_recv[0].tkeep),
    .aie_out_TSTRB      (axis_aie_recv[0].tkeep),
    .aie_out_TLAST      (axis_aie_recv[0].tlast),
    .aie_out_TVALID     (axis_aie_recv[0].tvalid),
    .aie_out_TREADY     (axis_aie_recv[0].tready),

    .data_out_TDATA     (axis_host_send[0].tdata),
    .data_out_TKEEP     (axis_host_send[0].tkeep),
    .data_out_TSTRB     (),
    .data_out_TLAST     (axis_host_send[0].tlast),
    .data_out_TVALID    (axis_host_send[0].tvalid),
    .data_out_TREADY    (axis_host_send[0].tready),

    .n_beats            (n_beats),
    .req_beats          (req_beats),

    .ap_start           (ap_start),
    .ap_ready           (ap_ready),
    .ap_done            (ap_done),
    .ap_idle            (),
    .ap_clk             (aclk),
    .ap_rst_n           (aresetn)
);

always_comb axis_host_send[0].tid = 0;

// Tie off unused interfaces
always_comb sq_rd.tie_off_m();
always_comb sq_wr.tie_off_m();
always_comb cq_rd.tie_off_s();
always_comb cq_wr.tie_off_s();
always_comb notify.tie_off_m();
