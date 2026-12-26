// Output of one chain of the GEMM graph: AI Engine stream (128 bits) -> card stream (512 bits)
// Packs n_words words to n_beats beats; the rest of the last beat is 0. This is the pack process of opendpu's gemm_io, plus the last beat's
// tlast, which Coyote needs at the end of a write.
#include <ap_int.h>
#include <ap_axi_sdata.h>
#include <hls_stream.h>

void gemm_pack(hls::stream<ap_axiu<128, 0, 0, 0> > &aie_out, hls::stream<ap_axiu<512, 0, 0, 0> > &data_out, unsigned int n_words, unsigned int n_beats) {
#pragma HLS INTERFACE axis port=aie_out
#pragma HLS INTERFACE axis port=data_out
#pragma HLS INTERFACE ap_none port=n_words
#pragma HLS INTERFACE ap_none port=n_beats
#pragma HLS INTERFACE ap_ctrl_hs port=return
    ap_uint<512> cur = 0;
    unsigned int words = 0;
    for (unsigned int b = 0; b < n_beats; b++) {
        for (int k = 0; k < 4; k++) {
#pragma HLS PIPELINE II=1 style=frp
#pragma HLS LOOP_FLATTEN
            ap_uint<128> x = 0;
            if (words < n_words) {
                x = aie_out.read().data;
                words++;
            }
            cur = (x, cur(511, 128));
            if (k == 3) {
                ap_axiu<512, 0, 0, 0> t;
                t.data = cur;
                t.keep = -1;
                t.strb = -1;
                t.last = b == n_beats - 1;
                data_out.write(t);
            }
        }
    }
}
