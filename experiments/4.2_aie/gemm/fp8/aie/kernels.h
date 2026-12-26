/*
 * aie_gemm_fp8 kernels: one tile of a GEMM chain (see gemm_fp8.cc).
 * Three port shapes: first tile (no result input), middle, last tile (no data output).
 * All streams carry 32-bit words: data = fp8 bytes packed 4 per word, results = fp32 bit patterns.
 */
#ifndef GEMM_FP8_KERNELS_H
#define GEMM_FP8_KERNELS_H

#include <adf.h>
#include "gemm_fp8_cfg.h"

/*
 * Tile data memory: 32 KB = 4 banks of 8 KB (0x30000, 0x32000, 0x34000, 0x36000); two accesses to the same bank in
 * one cycle cost a wait state (measured in aiesim: 225 of 1273 cycles per column before this layout). The buffers
 * that a loop touches together are therefore placed in different banks, by padding: the kernel object is the first
 * data symbol of the tile, at GEMM_OBJ_BASE = 0x30000 + 32 (sync buffer) + 1024 (stack). (Only speed depends on it;
 * sim.mk 'bankcheck' compares the address in the map files.)
 *      bank 0: stack, raw, A row 0      bank 1: fb      bank 2: A row 1      bank 3: lo2b, A row 2
 *   decode loop 1: load raw (0), store lo2b (3);  loop 2: load raw (0), lo2b (3), store fb (1)
 *   MAC loop: load fb (1), A rows (0, 2, 3), store raw (0)
 */
#define GEMM_OBJ_BASE  0x30420
#define GEMM_BANK(n)   (0x30000 + (n) * 0x2000)
#define GEMM_SZ_ROW    (GEMM_K * 4)
#define GEMM_SZ_FB     ((GEMM_KP + 16) * 4)
#define GEMM_PAD(pos, bank) ((pos) < GEMM_BANK(bank) ? GEMM_BANK(bank) - (pos) : 32)
#define GEMM_END0      (GEMM_OBJ_BASE + GEMM_KP + GEMM_SZ_ROW)
#define GEMM_POS1      (GEMM_END0 + GEMM_PAD(GEMM_END0, 1))
#define GEMM_END1      (GEMM_POS1 + GEMM_SZ_FB)
#define GEMM_POS2      (GEMM_END1 + GEMM_PAD(GEMM_END1, 2))
#define GEMM_END2      (GEMM_POS2 + GEMM_SZ_ROW)
#define GEMM_POS3      (GEMM_END2 + GEMM_PAD(GEMM_END2, 3))

class GemmFp8Base {
protected:
    alignas(32) unsigned char raw_[GEMM_KP];        /* the next B column as received (fp8 bytes) */
    alignas(32) float A0_[GEMM_K];                  /* A rows: fp32, scaled 2^+FP8_GB (3 x 4.8 KB) */
    char pad0_[GEMM_PAD(GEMM_END0, 1)];
    alignas(32) float fb_[GEMM_KP + 16];            /* the current B column (or A row) decoded: fp32, scaled 2^-FP8_GB */
    char pad1_[GEMM_PAD(GEMM_END1, 2)];
    alignas(32) float A1_[GEMM_K];
    char pad2_[GEMM_PAD(GEMM_END2, 3)];
    alignas(32) unsigned char lo2b_[GEMM_KP];       /* decode intermediate: 2 * magnitude bits (sign stripped) */
    alignas(32) float A2_[GEMM_K];
    int c_;                                         /* position in the chain, 0 .. GEMM_NT-1 */
public:
    GemmFp8Base(int c) : c_(c) { for (int i = 0; i < GEMM_KP; i++) raw_[i] = 0; }
};
#if (GEMM_POS3 + GEMM_KP + GEMM_SZ_ROW + 64) > 0x38000
#error "tile data memory exceeded"
#endif

class GemmFp8First : public GemmFp8Base {
public:
    GemmFp8First(int c) : GemmFp8Base(c) {}
    void run(input_stream_int32 *din, output_stream_int32 *dout, output_stream_int32 *rout);
    static void registerKernelClass() { REGISTER_FUNCTION(GemmFp8First::run); }
};

class GemmFp8Mid : public GemmFp8Base {
public:
    GemmFp8Mid(int c) : GemmFp8Base(c) {}
    void run(input_stream_int32 *din, input_stream_int32 *rin, output_stream_int32 *dout, output_stream_int32 *rout);
    static void registerKernelClass() { REGISTER_FUNCTION(GemmFp8Mid::run); }
};

class GemmFp8Last : public GemmFp8Base {
public:
    GemmFp8Last(int c) : GemmFp8Base(c) {}
    void run(input_stream_int32 *din, input_stream_int32 *rin, output_stream_int32 *rout);
    static void registerKernelClass() { REGISTER_FUNCTION(GemmFp8Last::run); }
};

/* single-tile chain (reduced tests only) */
class GemmFp8Solo : public GemmFp8Base {
public:
    GemmFp8Solo(int c) : GemmFp8Base(c) {}
    void run(input_stream_int32 *din, output_stream_int32 *rout);
    static void registerKernelClass() { REGISTER_FUNCTION(GemmFp8Solo::run); }
};

#endif
