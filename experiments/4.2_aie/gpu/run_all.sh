#!/bin/bash
# run_all.sh - build and run all the GEMM benchmarks (INT32, INT16, BF16, FP8, INT8) and print the final results.
#
#   ./run_all.sh            1200^3, final end-to-end result only (one line per precision)
#   ./run_all.sh -v         also print the kernel search and every measurement
#   ./run_all.sh 2048       another size (M=N=K)
#
# On Thor it builds and runs in place. Anywhere else (e.g. your Mac) it copies this folder to
# $THOR_HOST:$THOR_DIR (default thor:~/thor-gemm-1200) and runs it there over ssh.
set -euo pipefail

DIR=$(cd "$(dirname "$0")" && pwd)
NVCC=${NVCC:-/usr/local/cuda-13.2/bin/nvcc}

VERBOSE=() SIZE=()
for a in "$@"; do
  case "$a" in
    -v) VERBOSE=(-v) ;;
    ''|*[!0-9]*) echo "usage: $0 [-v] [size]" >&2; exit 2 ;;
    *) SIZE=("$a") ;;
  esac
done

if [ "$(uname -s)" != Linux ] || [ ! -x "$NVCC" ]; then
  HOST=${THOR_HOST:-thor}; RDIR=${THOR_DIR:-thor-gemm-1200}
  rsync -a --exclude .git --exclude int_gemm --exclude i32gemm --exclude lt_gemm "$DIR/" "$HOST:$RDIR/"
  exec ssh "$HOST" "cd $RDIR && ./run_all.sh $*"
fi

cd "$DIR"
make -s NVCC="$NVCC"
./int_gemm "${VERBOSE[@]}" all "${SIZE[@]}"     # INT32, INT16 on CUDA cores
./lt_gemm "${VERBOSE[@]}" all "${SIZE[@]}"      # BF16, FP8, INT8 on tensor cores
