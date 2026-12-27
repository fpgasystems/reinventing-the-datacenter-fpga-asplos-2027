/*
 * aie_gemm_fp8: dimensions of the fp8 GEMM (see /gemm_coord/SPEC.md).
 * Every value can be overridden with -D for the reduced simulation graphs.
 *
 *   C[M][NCOL] = A[M][K] * B[K][NCOL],  M = NCHAIN * NT * 3
 *   chain r = NT tiles; tile c of a chain holds rows 3c..3c+2 of the chain's A chunk.
 */
#ifndef GEMM_FP8_CFG_H
#define GEMM_FP8_CFG_H

#ifndef GEMM_K
#define GEMM_K      1200    /* dot-product length (columns of A = rows of B); multiple of 16 */
#endif
#ifndef GEMM_N
#define GEMM_N   1200    /* columns of B (= columns of C) */
#endif
#ifndef GEMM_NT
#define GEMM_NT     50      /* tiles per chain */
#endif
#ifndef GEMM_NCH
#define GEMM_NCH 8       /* chains (AIE rows) */
#endif
#ifndef GEMM_RPT
#define GEMM_RPT    3       /* A rows per tile */
#endif

#define GEMM_ROWS_PER_CHAIN (GEMM_NT * GEMM_RPT)
#define GEMM_M              (GEMM_NCH * GEMM_ROWS_PER_CHAIN)

/* 32-bit stream words per chain and iteration */
#define GEMM_IN_WORDS   ((GEMM_ROWS_PER_CHAIN * GEMM_K + GEMM_K * GEMM_N) / 4)
#define GEMM_OUT_WORDS  (GEMM_ROWS_PER_CHAIN * GEMM_N)

/* accumulators per row: 8-element chunk n of a dot product goes to accumulator n % GEMM_NACC */
#ifndef GEMM_NACC
#define GEMM_NACC   1
#endif

/* a column padded to whole 32-element decode steps (tile buffers only; nothing is padded on the streams) */
#define GEMM_KP (((GEMM_K + 31) / 32) * 32)

#if (GEMM_K % 16) != 0
#error "GEMM_K must be a multiple of 16 (one 128-bit stream read = 16 fp8 elements)"
#endif

#endif
