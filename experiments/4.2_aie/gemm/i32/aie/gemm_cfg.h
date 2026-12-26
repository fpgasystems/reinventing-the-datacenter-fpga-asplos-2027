/* aie_gemm_i32: geometry of the graph (SPEC.md). The reduced simulations override NT / N / NCH with
   aiecompiler --Xpreproc=-DGEMM_NT=... (and the same -D for sim/simfiles.cpp); K stays 1200. */
#ifndef GEMM_CFG_H
#define GEMM_CFG_H

#ifndef GEMM_NCH
#define GEMM_NCH 8            /* chains: one per AIE row, PLIO in<r> / out<r> */
#endif
#ifndef GEMM_NT
#define GEMM_NT 50            /* tiles per chain: tile(c, r), c = 0 .. NT - 1 */
#endif
#ifndef GEMM_RPT
#define GEMM_RPT 3            /* rows of A per tile */
#endif
#ifndef GEMM_K
#define GEMM_K 1200           /* elements per row of A = per column of B */
#endif
#ifndef GEMM_N
#define GEMM_N 1200           /* columns of B */
#endif

#endif
