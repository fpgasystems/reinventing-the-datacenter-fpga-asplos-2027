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

# Runs the GEMM in all formats (about 15 minutes): programs the card with the device image of each format, whose graph starts with the
# card, and runs the host program, which feeds the graph through the vFPGA from the card memory and checks every result. Writes the
# log to results/gemm_coyote.log and prints Table 8 of the paper (scripts/parse_aie.py); the summary is in results/aie_run.log.
# Run it on the host of the card (README.md, Run), with "make sw" and "make -C ../4.1_arm host" done.
# Usage: scripts/run_aie.sh [-b <PCIe address of the card>]
cd "$(dirname "$0")/.." || exit 1
BDF=""
while getopts "b:" opt; do
  case $opt in
    b) BDF=$OPTARG ;;
    *) echo "Usage: $0 [-b <PCIe address>]" >&2; exit 1 ;;
  esac
done
FAIL=0
check() { if [ "$1" = 0 ]; then echo "-- $2: ok"; else echo "-- $2: FAILED (rc=$1)"; FAIL=1; fi; }
mkdir -p results

{
date -u
echo "Artifact $(git describe --always --dirty), Coyote $(git -C ../4.1_arm/paper_coyote rev-parse --short HEAD~$(ls ../4.1_arm/coyote_patches/*.patch | wc -l)) + coyote_patches"

# The GEMM runs on the NUMA node of the card and needs up to 40 huge pages of 2 MiB there; they are reserved for this run
[ -n "$BDF" ] || BDF=$(lspci -Dn -d 10ee:b03f | head -1 | cut -d' ' -f1)
NODE=$(cat /sys/bus/pci/devices/$BDF/numa_node 2>/dev/null)
NUMA=""; H=/sys/kernel/mm/hugepages/hugepages-2048kB
if [ -n "$NODE" ] && [ "$NODE" -ge 0 ] && command -v numactl > /dev/null; then
  NUMA="numactl -N $NODE -m $NODE"; H=/sys/devices/system/node/node$NODE/hugepages/hugepages-2048kB
fi
PAGES=$(cat $H/nr_hugepages)
[ "$(cat $H/free_hugepages)" -ge 48 ] || echo $((PAGES + 48 - $(cat $H/free_hugepages))) | sudo tee $H/nr_hugepages > /dev/null

rm -f results/gemm_coyote.log
for f in bf16 i8 i16 i32 fp8; do
  ../4.1_arm/host/program_and_test.sh -p hw/builds/vck5000_$f/bitstreams/cyt_top.pdi -d ../4.1_arm/paper_coyote/driver/build/coyote_driver.ko \
    ${BDF:+-b $BDF} > results/program_$f.log 2>&1
  check $? "program the card with the $f graph"
  sudo timeout --kill-after=5 300 $NUMA builds/sw/gemm_$f -r 200 -b 10000 >> results/gemm_coyote.log 2>&1; check $? "GEMM $f"
  echo >> results/gemm_coyote.log
done
echo $PAGES | sudo tee $H/nr_hugepages > /dev/null

# Table 8 of the paper and the details of the runs (results/*.csv); Jetson Thor from results/paper-src
python3 scripts/parse_aie.py || FAIL=1
grep -q "^PASSED" results/gemm_coyote.log && ! grep -q "FAILED" results/gemm_coyote.log || FAIL=1
[ $FAIL = 0 ] && echo "RESULT: ALL OK" || echo "RESULT: FAILED"
exit $FAIL
} 2>&1 | tee results/aie_run.log
exit ${PIPESTATUS[0]}
