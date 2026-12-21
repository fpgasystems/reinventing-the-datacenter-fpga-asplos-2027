#!/usr/bin/env bash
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

set -euo pipefail

WARMUP_S=30
MEASURE_S=60
TOTAL_S=$((WARMUP_S + MEASURE_S))
BUF_SIZE=1073741824   # 1 GB, well above the MI210's L2 cache

BW_BIN=$1
OUT_DIR=$2
GPU_ID=$3

mkdir -p "$OUT_DIR"
PWR_LOG="$OUT_DIR/power.csv"
echo "elapsed_ms,power_W" > "$PWR_LOG"

START_TS=$(date +%s%3N)
(
    while true; do
        NOW_MS=$(( $(date +%s%3N) - START_TS ))
        PWR=$(rocm-smi --showpower 2>/dev/null | grep "GPU\[${GPU_ID}\]" | awk '{print $NF}')
        if [[ -n "$PWR" ]]; then
            echo "${NOW_MS},${PWR}" >> "$PWR_LOG"
        fi
        sleep 0.5   # rocm-smi is slow; do not oversample
    done
) &
POWER_PID=$!
trap "kill $POWER_PID 2>/dev/null" EXIT

"$BW_BIN" --duration=$TOTAL_S --warmup=$WARMUP_S --size=$BUF_SIZE 2>&1 | tee "$OUT_DIR/bwtest.log"
