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

"""Fig. 4b (FPGAs): HBM bandwidth, board power and energy efficiency per xbtest test mode.

    python3 xbtest/parse_xbtest.py --device U55C --out results/power_u55c.csv <log_dir> [<log_dir> ...]

Each <log_dir> is the log directory of one xbtest run (memory_HBM_combined_result.csv,
memory_HBM_power.csv). Bandwidth is xbtest's aggregate 'average total write+read BW'.
Power is the mean board power of a test after its first WARMUP_S one-second samples.
Efficiency (GB/J = GB/s / W) is computed per run; the CSV holds mean and sample std over the runs.
"""

import argparse
import os
import sys

import pandas as pd

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', '..', 'common', 'python'))
import units  # noqa: E402

WARMUP_S = 30

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('--device', required=True, help='device label for the CSV, e.g. U55C or V80')
parser.add_argument('--out', required=True, help='output CSV')
parser.add_argument('log_dirs', nargs='+')
args = parser.parse_args()

rows = []
for d in args.log_dirs:
    result = pd.read_csv(os.path.join(d, 'memory_HBM_combined_result.csv'))
    power = pd.read_csv(os.path.join(d, 'memory_HBM_power.csv'))
    column = 'power_consumption power' if 'power_consumption power' in power else 'Total_Power power'  # U55C / V80
    power = power[(power['Measurement valid'] == 'OK') & (power['Measurement ID'] > WARMUP_S)]
    power_W = power.groupby('test mode')[column].mean()
    for _, r in result.iterrows():
        bw_GBps = units.convert(r['average total write+read BW (MBps)'], 'MBps', 'GBps')
        rows.append({'mode': r['test mode'], 'bw': bw_GBps, 'power': power_W[r['test mode']],
                     'efficiency': bw_GBps / power_W[r['test mode']]})

stats = pd.DataFrame(rows).groupby('mode', sort=False).agg(['mean', 'std'])
out = pd.DataFrame({
    'device': args.device, 'mode': stats.index, 'runs': len(args.log_dirs), 'warmup_s': WARMUP_S,
    'bw_mean_GBps': stats['bw', 'mean'], 'bw_std_GBps': stats['bw', 'std'],
    'power_mean_W': stats['power', 'mean'], 'power_std_W': stats['power', 'std'],
    'efficiency_mean_GBpJ': stats['efficiency', 'mean'], 'efficiency_std_GBpJ': stats['efficiency', 'std'],
})
out.to_csv(args.out, index=False, float_format='%.4f')
print(out.to_string(index=False, float_format='%.3f'))
