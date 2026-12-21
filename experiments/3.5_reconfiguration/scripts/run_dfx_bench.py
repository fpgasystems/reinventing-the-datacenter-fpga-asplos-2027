#!/usr/bin/env python3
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

"""Fig. 5: reconfiguration latency of one partial image, as measured by the Coyote driver.

Program the build's full image (bitstreams/cyt_top.bit or .pdi) and load the driver first. Then, e.g.:
    python3 scripts/run_dfx_bench.py hw/builds/build_u55c_aes_200k                 # compressed image
    python3 scripts/run_dfx_bench.py hw/builds/build_u55c_aes_200k --uncompressed

Runs sw/build_sw/test_reconfig_latency, which loads bitstreams/config_0/vfpga_c0_0{,_uncompressed}.{bin,pdi} --iters times and
checks the app against a software reference after each reconfiguration (if a check fails, the run stops without a CSV).
Reads the time of each reconfiguration from the kernel log (`sudo dmesg`, driver built with COYOTE_DEBUG=1):
"app reconfiguration hardware time <t> us", from the start of the bitstream transfer to the end-of-startup interrupt.
Writes results/dfx_<device>_<app>_<lut_k>k_<compressed|uncompressed>.csv, one row per reconfiguration, with the
end-of-startup wait the driver set (eost_cycles, from /sys/kernel/coyote_sysfs_0/cyt_attr_eost).
"""

import argparse
import csv
import os
import re
import subprocess
from datetime import datetime, timezone

EXP_DIR = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('build_dir', help='hardware build folder, named build_<device>_<app>_<lut_k>k')
parser.add_argument('--uncompressed', action='store_true', help='load the uncompressed image (default: compressed)')
parser.add_argument('--iters', type=int, default=5, help='number of reconfigurations (default: 5)')
parser.add_argument('--bench', default=os.path.join(EXP_DIR, 'sw', 'build_sw', 'test_reconfig_latency'), help='benchmark binary')
parser.add_argument('--out', default=os.path.join(EXP_DIR, 'results'), help='output folder (default: results/)')
args = parser.parse_args()

device, app, lut_k = re.fullmatch(r'build_(u55c|v80)_(aes|hll|dist)_(\d+)k', os.path.basename(os.path.normpath(args.build_dir))).groups()
compressed = not args.uncompressed
image = os.path.join(args.build_dir, 'bitstreams', 'config_0',
                     'vfpga_c0_0' + ('' if compressed else '_uncompressed') + ('.pdi' if device == 'v80' else '.bin'))

PATTERN = r'app reconfiguration hardware time (\d+) us'
# The kernel log is a ring buffer: once full, old lines drop out, so count only lines newer than the last one before the run
t_start = float(re.findall(r'^\[\s*([\d.]+)\]', subprocess.run(['sudo', 'dmesg'], capture_output=True, text=True, check=True).stdout, re.M)[-1])
subprocess.run([args.bench, '--bitstream', image, '--app', app, '--iters', str(args.iters)], check=True)
# Only the lines printed during this run
log = subprocess.run(['sudo', 'dmesg'], capture_output=True, text=True, check=True).stdout
times_us = [t for ts, t in re.findall(r'^\[\s*([\d.]+)\].*' + PATTERN, log, re.M) if float(ts) > t_start]
if len(times_us) != args.iters:
    raise SystemExit(f'expected {args.iters} reconfiguration times in dmesg, found {len(times_us)}')

# End-of-startup wait set by the driver (clock cycles); the U55C latency includes it
with open('/sys/kernel/coyote_sysfs_0/cyt_attr_eost') as f:
    eost = f.read().split()[-1]
timestamp = datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')
os.makedirs(args.out, exist_ok=True)
path = os.path.join(args.out, f'dfx_{device}_{app}_{lut_k}k_{"compressed" if compressed else "uncompressed"}.csv')
with open(path, 'w', newline='') as f:
    writer = csv.writer(f)
    writer.writerow(['timestamp', 'device', 'lut_k', 'app', 'compressed', 'iteration', 'latency_us', 'eost_cycles'])
    for i, t in enumerate(times_us):
        writer.writerow([timestamp, device, lut_k, app, compressed, i, t, eost])
print(f'{path}: {", ".join(times_us)} us')
