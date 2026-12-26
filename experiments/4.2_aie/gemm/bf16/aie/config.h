// aie_gemm_bf16: geometry of the bf16 GEMM graph (see opendpu: gemm_coord/SPEC.md).
// The full design is the default; a reduced one for simulation is selected with
//   aiecompiler --Xpreproc=-DGEMM_K=96 --Xpreproc=-DGEMM_NB=6 --Xpreproc=-DGEMM_TILES=4 --Xpreproc=-DGEMM_CHAINS=1
#ifndef GEMM_BF16_CONFIG_H
#define GEMM_BF16_CONFIG_H

#ifndef GEMM_K
#define GEMM_K 1200        // length of a dot product = columns of A = rows of B
#endif
#ifndef GEMM_NB
#define GEMM_NB 1200       // B columns = columns of C
#endif
#ifndef GEMM_TILES
#define GEMM_TILES 50      // tiles per chain
#endif
#ifndef GEMM_CHAINS
#define GEMM_CHAINS 8      // chains = AIE rows
#endif
#define GEMM_RPT 3                                  // A rows per tile
#define GEMM_ROWS_PER_CHAIN (GEMM_RPT * GEMM_TILES) // 150
#define GEMM_M (GEMM_ROWS_PER_CHAIN * GEMM_CHAINS)  // rows of A and C
#define GEMM_LANES 8                                // fp32 lanes of one AIE1 fpmac
#define GEMM_KV (GEMM_K / GEMM_LANES)               // 128-bit stream beats (8 bf16) per row / column

#define GEMM_KS (GEMM_K / 16)                        // kernel steps per column (16 elements = 2 beats each)

#if (GEMM_K % 16) != 0
#error "GEMM_K must be a multiple of 16"
#endif
// result hand-over (kernels.cc): one cascade beat (3 results) per step; the last tile keeps the beats of a column
// in 32-byte slots: head room for the don't-care beats, then one slot per tile
#define GEMM_RES_HEAD (8 * (GEMM_KS - GEMM_TILES + 2))
#define GEMM_RES_WORDS (GEMM_RES_HEAD + 8 * (GEMM_TILES + 1))
// The tile data memory is 4 banks of 8 KB (0x38000..0x3ffff); a vector store and a vector load in the same bank in
// the same cycle cost a stall cycle (memory_stall in the aiesimulator VCD). The last tile stores one cascade beat
// per step while it loads A vectors, so its result buffers go to the last bank: the kernel object starts at
// 0x38420 (after the 1 KB stack), the A rows end at 0x3bc60, res starts at 0x3e000 = object + 23520.
#ifndef GEMM_RES_PAD
#if GEMM_K == 1200 && (8 * GEMM_RES_WORDS) <= 7168
#define GEMM_RES_PAD (23520 - (GEMM_RPT * GEMM_K * 4 + GEMM_RPT * 32 + 32 + 32))
#else
#define GEMM_RES_PAD 0
#endif
#endif
#if GEMM_TILES < 2
#error "GEMM_TILES must be >= 2"
#endif
#if GEMM_TILES > GEMM_KS - 1
#error "result hand-over needs GEMM_K/16 - 1 >= GEMM_TILES"
#endif
#if GEMM_NB < 2
#error "GEMM_NB must be >= 2"
#endif
#endif
