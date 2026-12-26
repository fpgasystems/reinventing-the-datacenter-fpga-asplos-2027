// aie_gemm_i16 (kernel shared with aie_gemm_bf16q): geometry of the quantized (int16) GEMM graph (opendpu: gemm_coord/SPEC_Q.md). The names are
// those of arm/gemm_common/gemm_layout.h, so one set of -D flags configures the graph, the golden tool and the ARM app.
// Full design = the defaults. Reduced graphs for simulation:
//   --Xpreproc=-DGEMM_NT=4 --Xpreproc=-DGEMM_N=12 --Xpreproc=-DGEMM_NCH=2      (K stays 1200: it sets the column cost)
#ifndef GEMM_BF16Q_CONFIG_H
#define GEMM_BF16Q_CONFIG_H

#ifndef GEMM_K
#define GEMM_K 1200        // length of a dot product = columns of A = rows of B
#endif
#ifndef GEMM_N
#define GEMM_N 1200        // columns of B = columns of C
#endif
#ifndef GEMM_NT
#define GEMM_NT 50         // tiles per chain
#endif
#ifndef GEMM_NCH
#define GEMM_NCH 8         // chains = AIE rows
#endif
#ifndef GEMM_NCG
#define GEMM_NCG 2         // column groups: chain r computes columns (r / NRB) * NC .. + NC - 1 for row block r % NRB
#endif
#ifndef GEMM_RPT
#define GEMM_RPT 6         // rows of A per tile
#endif
#if GEMM_NCG != 2 || GEMM_RPT != 6
#error "aie_gemm_i16 (kernel shared with aie_gemm_bf16q) is built for GEMM_NCG = 2, GEMM_RPT = 6"
#endif
#define GEMM_NB (GEMM_N / GEMM_NCG)                 // B columns seen by one chain (600)
#define GEMM_KS (GEMM_K / 16)                       // kernel steps per column (16 elements = 8 stream words each)
#define GEMM_KP (GEMM_K / 2)                        // k pairs = stream words per row / column

#if (GEMM_K % 16) != 0
#error "GEMM_K must be a multiple of 16"
#endif
// result hand-over (kernels.cc): one cascade beat (the 6 results of one tile) per step; the last tile keeps the beats
// of a column in 32-byte slots: head room for the don't-care beats, then one slot per tile
#define GEMM_RES_HEAD (8 * (GEMM_KS - GEMM_NT + 2))
#define GEMM_RES_WORDS (GEMM_RES_HEAD + 8 * (GEMM_NT + 1))
// The tile data memory is 4 banks of 8 KB (0x38000 .. 0x3ffff). The last tile stores one beat per step while it loads
// an A block every cycle; GEMM_RES_PAD moves its result buffers behind A into another bank (see kernels.h).
// Map of the last tile: stack 0x38020, kernel object 0x38420 = A (GEMM_KP x 32 B; 19200 B up to 0x3cf20 = banks 0..2
// for K = 1200); the result buffers start at the next bank boundary (0x3e000 = bank 3): a beat store / result load
// never meets the A block load of the same cycle (memory_stall in aiesimulator otherwise, 6 cycles per step).
#define GEMM_A_END (0x38420 + GEMM_KP * 32)
#define GEMM_RES_BASE (((GEMM_A_END + 0x1fff) / 0x2000) * 0x2000)
#ifndef GEMM_RES_PAD
#if GEMM_RES_BASE + 8 * GEMM_RES_WORDS + 512 <= 0x40000
#define GEMM_RES_PAD (GEMM_RES_BASE - GEMM_A_END)
#else
#define GEMM_RES_PAD 0
#endif
#endif
#if (GEMM_NT % 2) != 0 || (GEMM_NT * GEMM_RPT) / 4 > GEMM_KS
#error "GEMM_NT must be even and 6 * GEMM_NT <= 4 * GEMM_K / 16 (the last tile sends 4 result words per step)"
#endif
#if GEMM_NT < 2
#error "GEMM_NT must be >= 2"
#endif
#if GEMM_NT > GEMM_KS - 1
#error "result hand-over needs GEMM_K/16 - 1 >= GEMM_NT"
#endif
#if GEMM_NB < 4
#error "GEMM_N / GEMM_NCG must be >= 4"
#endif
#endif
