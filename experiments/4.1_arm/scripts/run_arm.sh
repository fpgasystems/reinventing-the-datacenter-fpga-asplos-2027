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

# Programs the card with the device image of hw/ (Linux boots with the benchmarks in /usr/bin), runs the memory benchmarks on the Arm
# cores through the card's serial console (about 15 minutes), writes their logs to results/*_coyote.log and prints Tables 5, 6 and 7 of
# the paper (scripts/parse_arm.py); the summary is in results/arm_run.log. Run it on the host of the card (README.md, Run).
# tinymembench, multichase and meabo with the commands of the opendpu logs (results/paper-src/*_mc1.log), except for meabo's matrix size.
# Usage: scripts/run_arm.sh [-b <PCIe address of the card>] [-t <serial port of the Arm cores>]
cd "$(dirname "$0")/.." || exit 1
BDF=""
TTY=""
while getopts "b:t:" opt; do
  case $opt in
    b) BDF=$OPTARG ;;
    t) TTY=$OPTARG ;;
    *) echo "Usage: $0 [-b <PCIe address>] [-t <serial port>]" >&2; exit 1 ;;
  esac
done
# The UART of the Arm cores is interface 2 of the card's USB serial device
[ -n "$TTY" ] || TTY=$(ls /dev/serial/by-id/usb-Xilinx_VCK5000*-if02-port0 2> /dev/null)
if [ "$(echo $TTY | wc -w)" != 1 ]; then
  echo "Error: give the serial port of the Arm cores with -t (/dev/serial/by-id/usb-Xilinx_VCK5000*-if02-port0 of the card)" >&2
  exit 1
fi
C="sudo python3 scripts/arm_console.py --tty $TTY --log results/arm_console.log"
FAIL=0
check() { if [ "$1" = 0 ]; then echo "-- $2: ok"; else echo "-- $2: FAILED (rc=$1)"; FAIL=1; fi; }
mkdir -p results

{
date -u
echo "Artifact $(git describe --always --dirty), Coyote $(git -C paper_coyote rev-parse --short HEAD~$(ls coyote_patches/*.patch | wc -l)) + coyote_patches"
rm -f results/tinymembench_coyote.log results/multichase_coyote.log results/meabo_coyote.log results/arm_console.log
host/program_and_test.sh -p hw/builds/vck5000/bitstreams/cyt_top.pdi -d paper_coyote/driver/build/coyote_driver.ko ${BDF:+-b $BDF} \
  > results/program.log 2>&1
check $? "program the card"
$C --login-timeout 300 'uname -a; nproc; free -m'
check $? "Linux on the Arm cores"
arm() { # arm <log> <command>: the command on the Arm cores, appended with its prompt line to results/<log>
  $C "$2" >> results/$1
  check $? "$2"
}
arm tinymembench_coyote.log "tinymembench"
arm multichase_coyote.log "multichase -m 512M -v"
arm multichase_coyote.log "multiload -n 5 -t 2 -m 512M -l memcpy-libc -v"
arm multichase_coyote.log "multiload -n 5 -t 2 -m 512M -l memset-libc -v"
# Linux has 2 GiB here (opendpu's had more), too little for the sparse matrix of phase 6 (16384 x 16384, 1.6 GB): it has 8192 x 8192
arm meabo_coyote.log "meabo -C 2 -r 8192 -c 8192"

# Tables 5, 6 and 7 of the paper (results/table*.csv); BlueField-2 from results/paper-src
python3 scripts/parse_arm.py || FAIL=1

[ $FAIL = 0 ] && echo "RESULT: ALL OK" || echo "RESULT: FAILED"
exit $FAIL
} 2>&1 | tee results/arm_run.log
exit ${PIPESTATUS[0]}
