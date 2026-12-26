/* aie_gemm_i32: the tile kernel (see kernels.h). int32 wraparound: 8 lanes of acc80, each truncated to 32 bits, then
   the lane sum (mod 2^32 = the reference's plain sum, gemm_fmt.h). */
#include <adf.h>
#include <aie_api/aie.hpp>
#include <aie_api/aie_adf.hpp>
#include "kernels.h"

#if GEMM_RPT != 3
#error "gemm_i32.cc is written for 3 rows of A per tile"
#endif
#if (GEMM_K % 8) != 0
#error "K must be a multiple of 8"
#endif

typedef aie::accum<acc80, 8> acc_t;

static inline int32 fold(const acc_t &acc) {
    return aie::reduce_add(acc.to_vector<int32>(0));
}

/* one loop iteration: 8 words of the B column in, forwarded, 3 MACs */
#define GEMM_BODY(HAS_DOUT)                                                             \
    {                                                                                   \
        const aie::vector<int32, 4> lo = readincr_v<4>(din);                            \
        const aie::vector<int32, 4> hi = readincr_v<4>(din);                            \
        if (HAS_DOUT) { writeincr(dout, lo); writeincr(dout, hi); }                     \
        const aie::vector<int32, 8> b = aie::concat(lo, hi);                            \
        acc0 = aie::mac(acc0, aie::load_v<8>(p0), b); p0 += 8;                          \
        acc1 = aie::mac(acc1, aie::load_v<8>(p1), b); p1 += 8;                          \
        acc2 = aie::mac(acc2, aie::load_v<8>(p2), b); p2 += 8;                          \
    }

template <bool HAS_RIN, bool HAS_DOUT>
static inline __attribute__((always_inline)) void gemm_i32_core(int32 *a, const int nfwd, const int nres, input_stream<int32> *din,
                                                                 input_stream<int32> *rin, output_stream<int32> *dout,
                                                                 output_stream<int32> *rout) {
    aie::set_saturation(aie::saturation_mode::none);
    /* 1. this tile's RPT rows of A */
    {
        int32 *restrict p = a;
        for (int i = 0; i < GEMM_RPT * GEMM_K / 4; i++) chess_prepare_for_pipelining chess_loop_range(8, ) {
            aie::store_v(p, readincr_v<4>(din));
            p += 4;
        }
    }
    /* 2. the rows of the downstream tiles */
    if (HAS_DOUT) {
        for (int r = 0; r < nfwd; r++)
            for (int i = 0; i < GEMM_K / 4; i++) chess_prepare_for_pipelining chess_loop_range(8, ) {
                writeincr(dout, readincr_v<4>(din));
            }
    }
    /* 3. the columns of B */
    int32 r0 = 0, r1 = 0, r2 = 0;
    for (int j = 0; j < GEMM_N; j++) {
        acc_t acc0 = aie::zeros<acc80, 8>(), acc1 = aie::zeros<acc80, 8>(), acc2 = aie::zeros<acc80, 8>();
        const int32 *restrict p0 = a, *restrict p1 = a + GEMM_K, *restrict p2 = a + 2 * GEMM_K;
        int n1 = 0;
        if (j > 0) {
            if (HAS_RIN) {
                /* the upstream results of column j - 1, one per iteration */
                n1 = nres;
                for (int i = 0; i < n1; i++) chess_prepare_for_pipelining {
                    GEMM_BODY(HAS_DOUT)
                    writeincr(rout, readincr(rin));
                }
            }
            writeincr(rout, r0);
            writeincr(rout, r1);
            writeincr(rout, r2);
        }
        for (int i = n1; i < GEMM_K / 8; i++) chess_prepare_for_pipelining {
            GEMM_BODY(HAS_DOUT)
        }
        r0 = fold(acc0);
        r1 = fold(acc1);
        r2 = fold(acc2);
    }
    /* 4. the results of the last column */
    if (HAS_RIN)
        for (int i = 0; i < nres; i++) writeincr(rout, readincr(rin));
    writeincr(rout, r0);
    writeincr(rout, r1);
    writeincr(rout, r2);
}

gemm_i32_first::gemm_i32_first(int c, int nt) : nfwd_((nt - 1 - c) * GEMM_RPT) {}
void gemm_i32_first::run(input_stream<int32> *din, output_stream<int32> *dout, output_stream<int32> *rout) {
    gemm_i32_core<false, true>(a_, nfwd_, 0, din, nullptr, dout, rout);
}

gemm_i32_mid::gemm_i32_mid(int c, int nt) : nfwd_((nt - 1 - c) * GEMM_RPT), nres_(c * GEMM_RPT) {}
void gemm_i32_mid::run(input_stream<int32> *din, input_stream<int32> *rin, output_stream<int32> *dout, output_stream<int32> *rout) {
    gemm_i32_core<true, true>(a_, nfwd_, nres_, din, rin, dout, rout);
}

gemm_i32_last::gemm_i32_last(int c, int nt) : nres_(c * GEMM_RPT) {}
void gemm_i32_last::run(input_stream<int32> *din, input_stream<int32> *rin, output_stream<int32> *rout) {
    gemm_i32_core<true, false>(a_, 0, nres_, din, rin, nullptr, rout);
}
