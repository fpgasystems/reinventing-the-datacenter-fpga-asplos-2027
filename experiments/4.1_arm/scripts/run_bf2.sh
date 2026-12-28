#!/bin/bash
######################################################################################
# MIT Licence
# Copyright (c) 2026, Systems Group, ETH Zurich
# All rights reserved.
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.
######################################################################################


# Tables 5-7, BlueField-2 column: builds the memory benchmarks of arm/src/ (arm/fetch_benchmarks.sh) natively with their own
# Makefiles and runs them on the DPU's Arm cores with the commands of the paper. multiload and meabo use all cores: by default
# all online cores (nproc), i.e., 8 on the BlueField-2 as in the paper.
# Writes tinymembench.log, multichase.log (multiload and multichase) and meabo.log to <out>, for scripts/parse_arm.py.
#   bash scripts/run_bf2.sh [-o <out>] [-c <cores>]     # defaults: results/bf2, $(nproc)
# Takes about 15 minutes.

set -euo pipefail

EXP_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="$EXP_DIR/results/bf2"
CORES=$(nproc)
while getopts "o:c:" opt; do
  case $opt in
    o) OUT=$OPTARG ;;
    c) CORES=$OPTARG ;;
    *) echo "Usage: $0 [-o <out>] [-c <cores>]" >&2; exit 1 ;;
  esac
done
B=$(mktemp -d)
trap 'rm -rf "$B"' EXIT

cp -r "$EXP_DIR/arm/src/tinymembench" "$EXP_DIR/arm/src/multichase" "$EXP_DIR/arm/src/meabo" "$B/"
make -C "$B/tinymembench"
make -C "$B/multichase" multichase multiload
# meabo with the flags of its Makefile; -fcommon: validation.h defines an (unused) variable in every file that includes it, which
# GCC 10 and newer reject by default
make -C "$B/meabo" ARCH= CFLAGS="-fopenmp -std=c99 -O3 -ffast-math -funroll-loops -ftree-vectorize -Wall -fmessage-length=0 \
    -frecord-gcc-switches -MMD -fcommon"

mkdir -p "$OUT"
rm -f "$OUT/tinymembench.log" "$OUT/multichase.log" "$OUT/meabo.log"
# run <log> <folder> <command>: the command in <folder>, appended with a prompt line to <out>/<log>.log
run() {
  echo "Running $3"
  echo "$(whoami)@$(hostname):~\$ $3" >> "$OUT/$1.log"
  (cd "$B/$2" && eval "$3") >> "$OUT/$1.log"
}
run tinymembench tinymembench "./tinymembench"
run multichase multichase "./multiload -n 5 -t $CORES -m 512M -l memcpy-libc -v"
run multichase multichase "./multiload -n 5 -t $CORES -m 512M -l memset-libc -v"
run multichase multichase "./multichase -m 512M -v"
run meabo meabo "./meabo.default -C $CORES"
echo "Logs in $OUT"
