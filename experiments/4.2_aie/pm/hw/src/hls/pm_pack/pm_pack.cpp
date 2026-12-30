// Output of the pattern matching graph: per position the 8 lanes of its SSD (two 128-bit words from the AI Engine) -> their sum, 16 SSDs
// per 512-bit beat to host memory, tlast on the last beat of every write request of req_beats beats. The order of the sum is
// pm_lane_sum (../../../../pm_stream.h).
#include <ap_int.h>
#include <ap_axi_sdata.h>
#include <hls_stream.h>

static float as_float(ap_uint<32> x) {
    union { unsigned int u; float f; } c;
    c.u = x;
    return c.f;
}

static ap_uint<32> as_bits(float x) {
    union { unsigned int u; float f; } c;
    c.f = x;
    return c.u;
}

void pm_pack(hls::stream<ap_axiu<128, 0, 0, 0> > &aie_out, hls::stream<ap_axiu<512, 0, 0, 0> > &data_out, unsigned int n_beats, unsigned int req_beats) {
#pragma HLS INTERFACE axis port=aie_out
#pragma HLS INTERFACE axis port=data_out
#pragma HLS INTERFACE ap_none port=n_beats
#pragma HLS INTERFACE ap_none port=req_beats
#pragma HLS INTERFACE ap_ctrl_hs port=return
    ap_uint<512> cur = 0;
    unsigned int k = 0;
    for (unsigned int b = 0; b < n_beats; b++) {
        for (int p = 0; p < 16; p++) {
#pragma HLS PIPELINE II=2 style=frp
#pragma HLS LOOP_FLATTEN
            const ap_uint<128> lo = aie_out.read().data;
            const ap_uint<128> hi = aie_out.read().data;
            float l[8];
            for (int i = 0; i < 4; i++) {
                l[i] = as_float(lo(32 * i + 31, 32 * i));
                l[4 + i] = as_float(hi(32 * i + 31, 32 * i));
            }
            const float ssd = ((l[0] + l[1]) + (l[2] + l[3])) + ((l[4] + l[5]) + (l[6] + l[7]));
            cur = (as_bits(ssd), cur(511, 32));
            if (p == 15) {
                ap_axiu<512, 0, 0, 0> t;
                t.data = cur;
                t.keep = -1;
                t.strb = -1;
                t.last = k == req_beats - 1;
                data_out.write(t);
                k = k == req_beats - 1 ? 0 : k + 1;
            }
        }
    }
}
