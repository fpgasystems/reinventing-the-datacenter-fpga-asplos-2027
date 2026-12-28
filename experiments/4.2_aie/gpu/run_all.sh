#!/bin/bash
# run_all.sh - build and run all the GEMM benchmarks (INT32, INT16, BF16, FP8, INT8) and print the final results.
#
#   ./run_all.sh            1200^3, final end-to-end result only (one line per precision)
#   ./run_all.sh -v         also print the kernel search and every measurement
#   ./run_all.sh 2048       another size (M=N=K)
#
# Run it on the Jetson Thor; NVCC (default: nvcc on the PATH) is the CUDA compiler. On another NVIDIA GPU, set SM to its compute
# capability, e.g. SM=89 ./run_all.sh for an L4 (the default, 110, is the Thor).
set -euo pipefail

DIR=$(cd "$(dirname "$0")" && pwd)
NVCC=${NVCC:-nvcc}

VERBOSE=() SIZE=()
for a in "$@"; do
  case "$a" in
    -v) VERBOSE=(-v) ;;
    ''|*[!0-9]*) echo "usage: $0 [-v] [size]" >&2; exit 2 ;;
    *) SIZE=("$a") ;;
  esac
done

cd "$DIR"
make -s NVCC="$NVCC"
./int_gemm "${VERBOSE[@]}" all "${SIZE[@]}"     # INT32, INT16 on CUDA cores
./lt_gemm "${VERBOSE[@]}" all "${SIZE[@]}"      # BF16, FP8, INT8 on tensor cores
