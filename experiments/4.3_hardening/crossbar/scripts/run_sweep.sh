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

# Builds the Coyote vFPGA of hw/ (one libstf Dictionary, 8 lanes) for each sweep point and routes it,
# in builds/w<W>_n<N>/: cmake, make project, make shell, then scripts/generate_reports.tcl.
# All tool output goes to build.log. Needs Vivado 2024.2 on PATH (the paper's version).
#
#   bash scripts/run_sweep.sh [--points "W:N ..."] [--jobs 6]
#
# --points  value width:ports pairs; default all 24 (W in 8 16 32 64, N in 2 4 8 16 32 64)
# --jobs    parallel builds; each needs about 12-20 GB of memory and takes hours

cd "$(dirname "$0")/.."

POINTS="8:2 8:4 8:8 8:16 8:32 8:64 16:2 16:4 16:8 16:16 16:32 16:64
        32:2 32:4 32:8 32:16 32:32 32:64 64:2 64:4 64:8 64:16 64:32 64:64"
JOBS=8
while [ $# -gt 0 ]; do
    case "$1" in
        --points) POINTS=$2; shift 2 ;;
        --jobs)   JOBS=$2;   shift 2 ;;
        *) echo "unknown argument: $1"; exit 1 ;;
    esac
done

# Other Vivado versions build fine, but their implementation results differ from the paper's (8-9% at 8:2 with 2025.2)
vivado -version | grep -q v2024.2 || echo "WARNING: Vivado 2024.2 is not on PATH; results will differ from the paper's"

build_point() {
    W=${1%:*}
    N=${1#*:}
    DIR=builds/w${W}_n${N}
    rm -rf $DIR  # always a clean full build
    mkdir -p $DIR
    echo "start $DIR"
    {
        cmake -S hw -B $DIR -DFDEV_NAME=u55c -DVALUE_WIDTH=$W -DNUM_PORTS=$N &&
        make -C $DIR project &&
        make -C $DIR shell &&
        vivado -mode batch -nojournal -nolog -source scripts/generate_reports.tcl -tclargs $DIR
    } > $DIR/build.log 2>&1
    if [ $? -eq 0 ]; then echo "done  $DIR"; else echo "FAIL  $DIR (see $DIR/build.log)"; fi
}
export -f build_point

echo $POINTS | tr ' ' '\n' | xargs -P $JOBS -I{} bash -c 'build_point {}'
