/*
 * fp8_decode.h: THE on-tile decode fp8 -> fp32 of aie_gemm_fp8 (AIE1 intrinsics). The only format dependent
 * kernel code; -DFP8_E5M2 switches E4M3 -> E5M2.
 *
 * What AIE1 offers (established with the tools, Vitis 2022.1, see the app README): no fp8 / bf16 type, no gather, no
 * vector AND / OR / shift; ONE vector operation per cycle (fp MAC 8 lanes, integer MAC 16 lanes, or a 32-lane int16
 * add / sub / min / max / select); only four 512-bit registers; loads can sign / zero extend bytes and stores can
 * pack or shift-round-saturate for free; the fp unit FLUSHES DENORMALS TO ZERO. So the cost of the decode is its
 * number of vector operations, and the fp8 subnormals have to be normalised with integer operations.
 *
 * The decode produces the fp32 pattern of  v * 2^-FP8_GB  (FP8_GB = 127 - bias - MB), i.e. the fp8 exponent field
 * moved up by MB instead of re-biased. With that scale the map from the 7 magnitude bits 'lo' to "fp32 exponent |
 * top mantissa bits" (in units of the fp8 code) is the concave piecewise linear function
 *        c(lo) = min over k = 0..MB of ( 2^k * lo + (MB - k) * 2^MB )  =  lo + sum_{k=1..MB} 2^(k-1) * min(lo, 2^(MB+1-k))
 * = lo + MB*2^MB for normal codes; it normalises the subnormals and gives 0 for lo == 0, with no select.
 * The matrix A is decoded once at load and multiplied by 2^(2*FP8_GB), so A' * B' = A * B exactly: every product and
 * every partial sum is the exact fp32 value of the unscaled computation (|A'| < 2^127, |B'| >= 2^-126 or 0).
 *
 * Per 32 elements: 1 int16 op + 2 x (1 + MB) integer MACs  (E4M3: 9 vector ops, E5M2: 7):
 *   loop 1   lo2 = (x + x) mod 256 = 2 * lo   x = sign extended byte; the truncation of the packing store strips
 *                                             the sign bit
 *   loop 2   acc  = ups(x as int8, 23)                       = lo * 2^23 - sign * 2^30
 *            acc += lo2 * (2^(21-MB) - 2^22)                 linear term, removes the 2^23
 *            acc += min(lo2, 2^(MB+2-k)) * 2^(20-MB+k)       k = 1..MB   (integer MAC with min pre-adder)
 *            fp32 pattern = lsrs(acc, -1) = c << (23-MB) | sign << 31, stored through the SRS of the store
 * NaN / inf codes are decoded like normal numbers (they are never generated; gemm_fp8_ref.h does the same).
 */
#ifndef FP8_DECODE_H
#define FP8_DECODE_H

#include <adf.h>

#ifdef FP8_E5M2
#define FP8_EB 5
#define FP8_MB 2
#define FP8_SCALE 0x1p110f                    /* 2^FP8_GB */
#else
#define FP8_EB 4
#define FP8_MB 3
#define FP8_SCALE 0x1p117f                    /* 2^FP8_GB */
#endif
#define FP8_BIAS8 ((1 << (FP8_EB - 1)) - 1)
#define FP8_GB    (127 - FP8_BIAS8 - FP8_MB)         /* decode scale: pattern = value * 2^-FP8_GB */

/* thresholds of the min terms, in units of lo2 = 2 * lo: 16 lanes each (the MAC takes lane i of both operands) */
#define FP8_T(k)   (short)(1 << (FP8_MB + 2 - (k)))
#define FP8_16X(v) v, v, v, v, v, v, v, v, v, v, v, v, v, v, v, v
alignas(64) static const short fp8_thr12[32] = { FP8_16X(FP8_T(1)), FP8_16X(FP8_T(2)) };
alignas(32) static const short fp8_thr3[16]  = { FP8_16X(FP8_T(3)) };
/* 32-bit MAC coefficients: [0] linear term, [k] min term k */
alignas(32) static const int fp8_zc[8] = { (1 << (21 - FP8_MB)) - (1 << 22), 1 << (21 - FP8_MB), 1 << (22 - FP8_MB),
                                           1 << (23 - FP8_MB), 0, 0, 0, 0 };

struct fp8_consts {
    v32int16 t12;       /* thresholds 1 | 2 */
    v16int16 t3;        /* threshold 3 (E4M3 only) */
    v8int32  zc;
};
static inline __attribute__((always_inline)) fp8_consts fp8_load_consts(void)
{
    fp8_consts k;
    k.t12 = *(const v32int16 *)fp8_thr12;
    k.t3  = *(const v16int16 *)fp8_thr3;
    k.zc  = *(const v8int32 *)fp8_zc;
    return k;
}

#define FP8_LANES_LO 0x76543210u
#define FP8_LANES_HI 0xfedcba98u
#define FP8_Z(j)     ((unsigned)(j) * 0x11111111u)      /* all 16 lanes take coefficient j */

/* 16 elements: x8 = the raw bytes, lo2 = 2 * lo -> 16 fp32 patterns of value * 2^-FP8_GB.
   One 1024-bit operand register: lanes 0..15 lo2, 16..31 threshold 3, 32..63 thresholds 1 | 2. */
static inline __attribute__((always_inline)) v16int32 fp8_widen(v16int8 x8, v16int16 lo2, const fp8_consts &k)
{
    const v64int16 b = concat(concat(lo2, k.t3), k.t12);
    v16acc48 acc = ups(x8, 23);
    acc = mac16(acc, b, 0, FP8_LANES_LO, FP8_LANES_HI, k.zc, 0, FP8_Z(0), FP8_Z(0));
    acc = mac16_min(acc, b, 0, FP8_LANES_LO, FP8_LANES_HI, 32, k.zc, 0, FP8_Z(1), FP8_Z(1));
    acc = mac16_min(acc, b, 0, FP8_LANES_LO, FP8_LANES_HI, 48, k.zc, 0, FP8_Z(2), FP8_Z(2));
#if FP8_MB == 3
    acc = mac16_min(acc, b, 0, FP8_LANES_LO, FP8_LANES_HI, 16, k.zc, 0, FP8_Z(3), FP8_Z(3));
#endif
    return lsrs(acc, -1);
}

/*
 * A whole buffer in two loops (each pipelines on the 4 512-bit registers of the tile):
 *   fp8_strip_buf: n bytes raw -> n bytes lo2b = 2 * magnitude bits                    1 vector op per 32 elements
 *   fp8_widen_buf: steps [i0, i1) of 32 elements: raw + lo2b -> fp32 patterns in fb    2 * (1 + MB) integer MACs
 * fp8_widen_buf uses no stream; SIDE is a hook called once per step with the step index (the kernel moves result
 * words in these otherwise idle stream slots).
 */
static inline __attribute__((always_inline)) void fp8_strip_buf(const unsigned char *restrict raw,
                                                                unsigned char *restrict lo2b, int n)
{
    /* 2 * lo = (x + x) mod 256: the packing store truncates (saturation is off), which strips the sign */
    const v32int8 *restrict rp = (const v32int8 *)raw;
    v32int8 *restrict cp = (v32int8 *)lo2b;
    for (int i = 0; i < n / 32; i++)
        chess_prepare_for_pipelining chess_loop_range(2, )
    {
        const v32int16 x = unpack(*rp++);
        /* x + x with both operands taken from the same register (no second copy of x) */
        *cp++ = pack(add32(x, 0, 0x06040200u, 0x0E0C0A08u, 0x3210u, 0, 0x06040200u, 0x0E0C0A08u, 0x3210u));
    }
}

struct fp8_no_side { inline __attribute__((always_inline)) void operator()(int) const {} };

template <typename SIDE>
static inline __attribute__((always_inline)) void fp8_widen_buf(const unsigned char *restrict raw,
                                                                const unsigned char *restrict lo2b,
                                                                float *restrict fb, int i0, int i1,
                                                                const fp8_consts &k, const SIDE &side)
{
    /* two independent accumulators per step: the SRS stores of one overlap the MACs of the other */
    const v16int8 *restrict rp = (const v16int8 *)(raw + 32 * i0);
    const v16uint8 *restrict cp = (const v16uint8 *)(lo2b + 32 * i0);
    v16int32 *restrict fp = (v16int32 *)(fb + 32 * i0);
    for (int i = i0; i < i1; i++)
        chess_prepare_for_pipelining chess_loop_range(1, )
    {
        side(i);
        const v16int32 p0 = fp8_widen(*rp++, unpack(*cp++), k);
        const v16int32 p1 = fp8_widen(*rp++, unpack(*cp++), k);
        *fp++ = p0;
        *fp++ = p1;
    }
}

static inline __attribute__((always_inline)) void fp8_decode_buf(const unsigned char *restrict raw,
                                                                 unsigned char *restrict lo2b, float *restrict fb,
                                                                 int n, const fp8_consts &k)
{
    fp8_strip_buf(raw, lo2b, n);
    fp8_widen_buf(raw, lo2b, fb, 0, n / 32, k, fp8_no_side());
}

#endif
