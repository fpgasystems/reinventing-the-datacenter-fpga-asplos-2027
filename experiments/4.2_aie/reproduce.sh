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

# The whole experiment (README.md): build (one device image per GEMM format, Vivado and Vitis 2025.2, about 3 hours with -j 5),
# compile (the Coyote driver and the host programs) and test (programs the card with each format, runs the GEMMs and prints Table 8).
# Without a stage, all three; with stages, only those, e.g. build on a build machine and "compile test" on the host of the card.
# AIE_LIBS=<folder> in the environment for aiecompiler on hosts older than Ubuntu 22.04 (README.md, Build).
# Usage: ./reproduce.sh [build] [compile] [test] [-b <PCIe address of the card>] [-j <parallel builds, default 1>]
set -e
cd "$(dirname "$0")"
STAGES=()
TEST_ARGS=()
JOBS=1
while [ $# -gt 0 ]; do
  case $1 in
    build|compile|test) STAGES+=("$1"); shift ;;
    -b) [ $# -ge 2 ] || { echo "$1 needs a value" >&2; exit 1; }; TEST_ARGS+=("$1" "$2"); shift 2 ;;
    -j) [ $# -ge 2 ] || { echo "$1 needs a value" >&2; exit 1; }; JOBS=$2; shift 2 ;;
    *) echo "Usage: $0 [build] [compile] [test] [-b <PCIe address of the card>] [-j <parallel builds>]" >&2; exit 1 ;;
  esac
done
[ ${#STAGES[@]} -gt 0 ] || STAGES=(build compile test)

for stage in "${STAGES[@]}"; do
  echo "== $stage"
  case $stage in
    build)   make -C ../4.1_arm coyote && make -j "$JOBS" hw ;;
    compile) make -C ../4.1_arm host && make sw ;;
    test)    scripts/run_aie.sh "${TEST_ARGS[@]}" ;;
  esac
done
