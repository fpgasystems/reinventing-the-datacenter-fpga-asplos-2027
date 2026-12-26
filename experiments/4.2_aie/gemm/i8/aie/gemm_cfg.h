/*
 * aie_gemm_fp8q: geometry of the graph (gemm_coord/SPEC_Q.md). Same macro names as arm/gemm_common/gemm_layout.h.
 * The reduced simulations override NT / N / NCH / K with aiecompiler --Xpreproc=-DGEMM_NT=... (and the same -D for
 * sim/simfiles.cpp).
 *
 *   C[M][N] = A[M][K] * B[K][N] in int8 -> int32, GEMM_NCG column groups:
 *   chain r (AIE row r, NT tiles): row block r % (NCH / NCG) of A (NT * RPT rows), columns of group r / (NCH / NCG).
 */
#ifndef GEMM_CFG_H
#define GEMM_CFG_H

#ifndef GEMM_NCH
#define GEMM_NCH 8            /* chains: one per AIE row, PLIO in<r> / out<r> */
#endif
#ifndef GEMM_NT
#define GEMM_NT 50            /* tiles per chain */
#endif
#ifndef GEMM_RPT
#define GEMM_RPT 6            /* rows of A per tile (fixed by the kernel: 6 lane pairs of one int8 MAC) */
#endif
#ifndef GEMM_K
#define GEMM_K 1200           /* elements per row of A = per column of B */
#endif
#ifndef GEMM_N
#define GEMM_N 1200           /* columns of B */
#endif
#ifndef GEMM_NCG
#define GEMM_NCG 2            /* column groups */
#endif

/* kernel-side derived values (names of their own: gemm_layout.h defines GEMM_NC etc. itself) */
#define GQ_NC     (GEMM_N / GEMM_NCG)     /* B columns seen by one chain */
#define GQ_BLKS   (GEMM_K / 16)           /* 16-element steps per row / column = 128-bit stream words */
#define GQ_SUPER  (GEMM_K / 48)           /* loop iterations per column: 3 steps, 2 cascade beats */
#define GQ_BEATS  (2 * GQ_SUPER)          /* cascade beats per column */

#if GEMM_RPT != 6
#error "the fp8q kernel computes exactly 6 rows of A per tile"
#endif
#if (GEMM_K % 48) != 0
#error "GEMM_K must be a multiple of 48 (3 steps of 16 elements per loop iteration)"
#endif
#if (GEMM_NT % 2) != 0 || GEMM_NT < 2 || GEMM_NT > GQ_BEATS
#error "GEMM_NT must be even, >= 2 and <= 2 * GEMM_K / 48 (one cascade beat per tile and column)"
#endif
#if GQ_NC < 3 || GQ_SUPER < 3
#error "at least 3 columns of B per chain and GEMM_K >= 144"
#endif
#if (GEMM_K * 6 > 16384)
#error "A rows of a tile exceed the data memory budget"
#endif

#endif
