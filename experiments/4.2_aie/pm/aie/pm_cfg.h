// Sliding-window pattern matching (gpu/swpm.cu) on the AI Engine: geometry of the chain, shared by the graph and the host program.
// The simulations of a short chain set PM_NT with -D (aiecompiler --Xpreproc=-DPM_NT=<n>, and the same for the host side).
#pragma once

#ifndef PM_NT
#define PM_NT 400                   // tiles of the chain: all tiles of the array
#endif
#define PM_SEG 512                  // pattern values per tile
#define PM_WIN (PM_NT * PM_SEG)     // window = pattern length, 64 * 8 * 400 = 204,800 in swpm.cu
#define PM_LANES 8                  // positions per block
#define PM_HDR 16                   // header words of a run; word 0 = number of blocks
#define PM_COLS 50                  // columns of the array
