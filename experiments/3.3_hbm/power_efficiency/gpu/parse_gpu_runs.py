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
######################################################################################

"""Fig. 4b (GPUs): device-to-device copy bandwidth, board power and energy efficiency.

    python3 gpu/parse_gpu_runs.py --device L4 --out results/power_l4.csv <run_dir> [<run_dir> ...]

Each <run_dir> is written by run_nvidia.sh or run_amd.sh: bwtest.log (one aggregate read+write
'BW_GBps,<x>' line per second of the measurement window) and power.csv (elapsed_ms, power_W).
Power samples of the first WARMUP_S seconds are dropped. Efficiency (GB/J = GB/s / W) is computed
per run; the CSV holds mean and sample std over the runs.
"""

import argparse
import os

import pandas as pd

WARMUP_S = 30

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('--device', required=True, help='device label for the CSV, e.g. L4, H100 or MI210')
parser.add_argument('--out', required=True, help='output CSV')
parser.add_argument('run_dirs', nargs='+')
args = parser.parse_args()

rows = []
for d in args.run_dirs:
    with open(os.path.join(d, 'bwtest.log')) as f:
        bw_GBps = pd.Series([float(line.split(',')[1]) for line in f if line.startswith('BW_GBps,')]).mean()
    power = pd.read_csv(os.path.join(d, 'power.csv'))
    power_W = power.loc[power['elapsed_ms'] >= WARMUP_S * 1000, 'power_W'].mean()
    rows.append({'bw': bw_GBps, 'power': power_W, 'efficiency': bw_GBps / power_W})

runs = pd.DataFrame(rows)
out = pd.DataFrame([{
    'device': args.device, 'mode': 'dtod', 'runs': len(runs), 'warmup_s': WARMUP_S,
    'bw_mean_GBps': runs['bw'].mean(), 'bw_std_GBps': runs['bw'].std(),
    'power_mean_W': runs['power'].mean(), 'power_std_W': runs['power'].std(),
    'efficiency_mean_GBpJ': runs['efficiency'].mean(), 'efficiency_std_GBpJ': runs['efficiency'].std(),
}])
out.to_csv(args.out, index=False, float_format='%.4f')
print(out.to_string(index=False, float_format='%.3f'))
