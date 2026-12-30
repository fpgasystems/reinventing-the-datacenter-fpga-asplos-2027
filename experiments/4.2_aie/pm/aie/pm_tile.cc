// Sliding-window pattern matching: the tile kernel (pm_tile.h). Two positions at a time, the 8 lanes are 8 pattern values: per step
// d = P[8m .. 8m+7] - S[i + 8m .. i + 8m + 7] (fpsub with the window) and acc += d * d (fpmac), as d = a - p; acc = fmaf(d, d, acc) in
// swpm.cu. On AIE1 the accumulator and the result of every float vector instruction must be in wr2, wr3, wd0 or wd1: the two
// accumulators, the pattern chunk and d fit, so the loop issues one float instruction per cycle. Each loop of 64 steps fills and drains
// the pipeline, which costs idle cycles; with two positions per loop, a block of 8 positions has 4 loops instead of 8.
#include <adf.h>
#include "pm_tile.h"

#if PM_NT < 2
#error "the chain needs at least 2 tiles"
#endif

// the next 8 values of a stream
static inline __attribute__((always_inline)) v8float pm_read8(input_stream<int32> *din) {
    const v4float lo = as_v4float(readincr_v4(din));
    const v4float hi = as_v4float(readincr_v4(din));
    return concat(lo, hi);
}

static inline __attribute__((always_inline)) void pm_write8(output_stream<int32> *out, v8float v) {
    writeincr(out, as_v4int32(ext_v(v, 0)));
    writeincr(out, as_v4int32(ext_v(v, 1)));
}

// positions 8 b + r and 8 b + r + 1, which share the pattern chunk and the window; the last tile sends the 8 + 8 lanes of the pair
// before (q0, q1, if WQ), so that its stream writes do not wait for the results of this pair
template <bool FIRST, bool LAST, bool WQ>
static inline __attribute__((always_inline)) void pm_pair(const int r, const v8float *restrict pc, const v8float *restrict pw,
                                                          input_cascade<float> *cin, output_cascade<float> *cout,
                                                          output_stream<int32> *sout, v8float &q0, v8float &q1) {
    v8float a0, a1;
    if constexpr (FIRST) {
        a0 = null_v8float();
        a1 = null_v8float();
    } else {
        a0 = readincr_v8(cin);
        a1 = readincr_v8(cin);
    }
    const v8float *restrict p = pc;
    v16float x = concat(pw[0], pw[1]);
    for (int m = 0; m < PM_SEG / 8; m++) chess_prepare_for_pipelining chess_loop_range(PM_SEG / 8, PM_SEG / 8) {
        const v8float pm = *p++;
        const v8float d0 = fpsub(pm, x, r, 0x76543210);
        a0 = fpmac(a0, d0, 0, 0x76543210, 0, 0x76543210);
        const v8float d1 = fpsub(pm, x, r + 1, 0x76543210);
        a1 = fpmac(a1, d1, 0, 0x76543210, 0, 0x76543210);
        x = concat(ext_w(x, 1), pw[m + 2]);
    }
    if constexpr (LAST) {
        if constexpr (WQ) {
            pm_write8(sout, q0);
            pm_write8(sout, q1);
        }
        q0 = a0;
        q1 = a1;
    } else {
        writeincr(cout, a0);
        writeincr(cout, a1);
    }
}

// one block, 8 positions; slot s holds the oldest chunk of the window, which is slots s .. s + 64; HEAD: the first block of the run
template <bool FIRST, bool LAST, bool HEAD>
static inline __attribute__((always_inline)) void pm_block(const v8float *restrict pc, v8float *restrict w, int &s,
                                                           input_stream<int32> *din, input_cascade<float> *cin,
                                                           output_stream<int32> *dout, output_cascade<float> *cout,
                                                           output_stream<int32> *sout, v8float &q0, v8float &q1) {
    {
        const v8float c = pm_read8(din);
        const int sn = s == 0 ? PM_CHUNKS - 1 : s - 1;
        w[sn] = c;
        w[sn + PM_CHUNKS] = c;
    }
    // the next tile needs the oldest chunk for this block: send it before the cascade beats
    if constexpr (!LAST) pm_write8(dout, w[s]);
    const v8float *restrict pw = w + s;
    pm_pair<FIRST, LAST, !HEAD>(0, pc, pw, cin, cout, sout, q0, q1);
    pm_pair<FIRST, LAST, true>(2, pc, pw, cin, cout, sout, q0, q1);
    pm_pair<FIRST, LAST, true>(4, pc, pw, cin, cout, sout, q0, q1);
    pm_pair<FIRST, LAST, true>(6, pc, pw, cin, cout, sout, q0, q1);
    s = s == PM_CHUNKS - 1 ? 0 : s + 1;
}

template <bool FIRST, bool LAST>
static inline __attribute__((always_inline)) void pm_core(float *pat, float *win, const int nfwd, input_stream<int32> *din,
                                                          input_cascade<float> *cin, output_stream<int32> *dout,
                                                          output_cascade<float> *cout, output_stream<int32> *sout) {
    v8float *restrict pc = (v8float *)pat;
    v8float *restrict w = (v8float *)win;

    // 1. header
    int nb = 0;
    for (int i = 0; i < PM_HDR / 4; i++) {
        const v4int32 h = readincr_v4(din);
        if (i == 0) nb = ext_elem(h, 0);
        if constexpr (!LAST) writeincr(dout, h);
    }

    // 2. this tile's pattern segment
    for (int i = 0; i < PM_SEG / 8; i++) chess_prepare_for_pipelining pc[i] = pm_read8(din);

    // 3. the pattern of the following tiles, then the start of the stream, which this tile does not need (512 g values each)
    if constexpr (!LAST) {
        for (int i = 0; i < nfwd / 4; i++) chess_prepare_for_pipelining chess_loop_range(4, ) writeincr(dout, readincr_v4(din));
    }

    // 4. the first 64 chunks of the window
    for (int k = 0; k < PM_CHUNKS - 1; k++) chess_prepare_for_pipelining {
        const v8float c = pm_read8(din);
        w[k] = c;
        w[k + PM_CHUNKS] = c;
    }

    // 5. the blocks
    int s = 0;
    v8float q0 = null_v8float(), q1 = null_v8float();
    if constexpr (LAST) {
        pm_block<FIRST, LAST, true>(pc, w, s, din, cin, dout, cout, sout, q0, q1);
        for (int b = 1; b < nb; b++) chess_loop_range(1, ) pm_block<FIRST, LAST, false>(pc, w, s, din, cin, dout, cout, sout, q0, q1);
        pm_write8(sout, q0);
        pm_write8(sout, q1);
    } else {
        for (int b = 0; b < nb; b++) chess_loop_range(1, ) pm_block<FIRST, LAST, false>(pc, w, s, din, cin, dout, cout, sout, q0, q1);
    }
}

pm_first::pm_first(int c) : nfwd_(2 * PM_SEG * (PM_NT - 1 - c)) {}
void pm_first::run(input_stream<int32> *din, output_stream<int32> *dout, output_cascade<float> *cout) {
    pm_core<true, false>(pat_, win_, nfwd_, din, nullptr, dout, cout, nullptr);
}

pm_mid::pm_mid(int c) : nfwd_(2 * PM_SEG * (PM_NT - 1 - c)) {}
void pm_mid::run(input_stream<int32> *din, input_cascade<float> *cin, output_stream<int32> *dout, output_cascade<float> *cout) {
    pm_core<false, false>(pat_, win_, nfwd_, din, cin, dout, cout, nullptr);
}

void pm_last::run(input_stream<int32> *din, input_cascade<float> *cin, output_stream<int32> *sout) {
    pm_core<false, true>(pat_, win_, 0, din, cin, nullptr, nullptr, sout);
}
