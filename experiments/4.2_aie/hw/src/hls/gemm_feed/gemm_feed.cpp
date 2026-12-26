// Input of one chain of the GEMM graph: card stream (512 bits) -> AI Engine stream (128 bits)
// Forwards the first n_words words of n_beats beats, i.e., the AI Engine gets no padding if the input ends within a beat. This is the feed
// process of opendpu's gemm_io; the burst addresses, which gemm_io also generates, come from Coyote here.
#include <ap_int.h>
#include <ap_axi_sdata.h>
#include <hls_stream.h>

void gemm_feed(hls::stream<ap_axiu<512, 0, 0, 0> > &data_in, hls::stream<ap_axiu<128, 0, 0, 0> > &aie_in, unsigned int n_words, unsigned int n_beats) {
#pragma HLS INTERFACE axis port=data_in
#pragma HLS INTERFACE axis port=aie_in
#pragma HLS INTERFACE ap_none port=n_words
#pragma HLS INTERFACE ap_none port=n_beats
#pragma HLS INTERFACE ap_ctrl_hs port=return
    ap_uint<512> cur = 0;
    unsigned int words = 0;
    for (unsigned int b = 0; b < n_beats; b++) {
        for (int k = 0; k < 4; k++) {
#pragma HLS PIPELINE II=1 style=frp
#pragma HLS LOOP_FLATTEN
            if (k == 0) cur = data_in.read().data;
            if (words < n_words) {
                ap_axiu<128, 0, 0, 0> x;
                x.data = cur(128 * k + 127, 128 * k);
                x.keep = -1;
                x.strb = -1;
                x.last = 0;
                aie_in.write(x);
                words++;
            }
        }
    }
}
