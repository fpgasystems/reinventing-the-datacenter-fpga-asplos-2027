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


"""Table 8: GEMM throughput of the AI Engine (VCK5000) and the Jetson Thor's GPU, per number format, and pattern matching throughput.

    python3 scripts/parse_aie.py            # results/*.log -> results/{gemm,pm}_{aie,thor}.csv, then Table 8
    python3 scripts/parse_aie.py --paper    # Table 8 from results/paper-src/*.csv

The logs of the host program, one per format (gemm_<format>.log), become gemm_aie.csv: per format the single GEMM
(mean, min and max over the runs) and the GEMMs back to back (mean), with the card memory traffic and the result check.
The log of the GPU benchmarks (gemm_thor.log) becomes gemm_thor.csv: the median end-to-end time of one GEMM per format.
The logs of the pattern matching, pm_aie.log (host program) and pm_thor.log (gpu/swpm), become pm_aie.csv and pm_thor.csv: the time of the
whole stream (on the AI Engine, the mean over the runs), the matches found and, on the AI Engine, the result check. Pattern matching
throughput = 3 * positions * window / that time, as swpm.cu counts it.
A device without a CSV in results/ is taken from results/paper-src/. Throughput = 2 * M * N * K / the time of one GEMM; on
the AI Engine, the mean single GEMM. Speed-up = AI Engine / Thor. --device names the GPU of gemm_thor.log and pm_thor.log, if it is not
the Jetson Thor.
"""

import argparse
import glob
import os
import re
import sys

import pandas as pd

EXP_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
PAPER_DIR = os.path.join(EXP_DIR, 'results', 'paper-src')
sys.path.insert(0, os.path.join(EXP_DIR, '..', '..', 'common', 'python'))
import units  # noqa: E402

# Formats in the order of the table, with the names the host program and the GPU benchmarks print
FORMATS = {'int32': ('i32', 'INT32', 'TOP/s'), 'int16': ('i16', 'INT16', 'TOP/s'), 'int8': ('i8', 'INT8', 'TOP/s'),
           'bf16': ('bf16', 'BF16', 'TFLOP/s'), 'fp8': ('fp8', 'FP8', 'TFLOP/s')}

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('--paper', action='store_true', help='print the table from results/paper-src/ (no logs are read)')
parser.add_argument('--logs', default=os.path.join(EXP_DIR, 'results'), help='folder of the logs and CSVs (default: results/)')
parser.add_argument('--device', default='Jetson Thor', help='GPU of gemm_thor.log and pm_thor.log (default: Jetson Thor)')
args = parser.parse_args()


def parse_aie(path):
    with open(path) as f:
        text = f.read()
    fmt, m, k, n, chains = re.search(r'GEMM (\w+): \[(\d+) x (\d+)\] \* \[\d+ x (\d+)\], (\d+) chains', text).groups()
    fmt = next(f for f, (name, _, _) in FORMATS.items() if name == fmt)
    single = re.search(r'^Single GEMM\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)\s+[\d.]+\s+([\d.]+)\s+([\d.]+)', text, re.M)
    b2b = re.search(r'^(\d+) GEMMs back to back\s+([\d.]+)\s+[\d.]+\s+([\d.]+)\s+([\d.]+)', text, re.M)
    config = {'device': 'VCK5000', 'format': fmt, 'm': int(m), 'n': int(n), 'k': int(k), 'chains': int(chains)}
    check = 'PASSED' if re.search(r'^PASSED$', text, re.M) else 'FAILED'
    return [
        {**config, 'mode': 'single', 'gemms': len(re.findall(r'^Run\s+\d+:', text, re.M)),
         'time_mean_ms': float(single.group(1)), 'time_min_ms': float(single.group(2)), 'time_max_ms': float(single.group(3)),
         'card_rd_GBps': float(single.group(4)), 'card_wr_GBps': float(single.group(5)), 'check': check},
        {**config, 'mode': 'back_to_back', 'gemms': int(b2b.group(1)), 'time_mean_ms': float(b2b.group(2)),
         'card_rd_GBps': float(b2b.group(3)), 'card_wr_GBps': float(b2b.group(4)), 'check': check},
    ]


def parse_thor(path):
    with open(path) as f:
        text = f.read()
    return [{'device': args.device, 'format': next(f for f, (_, name, _) in FORMATS.items() if name == fmt),
             'm': int(m), 'n': int(n), 'k': int(k), 'time_median_ms': float(ms)}
            for fmt, m, n, k, ms in re.findall(r'^(\w+)\s+GEMM (\d+)x(\d+)x(\d+): ([\d.]+) ms end-to-end', text, re.M)]


def parse_pm(path, device):
    # The host program (pm_aie.log) and gpu/swpm (pm_thor.log) print the same summary
    with open(path) as f:
        text = f.read()
    win, n, p = re.search(r'^WIN=(\d+)\s+stream N=(\d+) .*positions P=(\d+)', text, re.M).groups()
    ms = float(re.search(r'^elapsed ([\d.]+) ms', text, re.M).group(1))
    row = {'device': device, 'window': int(win), 'values': int(n), 'positions': int(p),
           'matches': int(re.search(r'^MATCHES FOUND: (\d+)', text, re.M).group(1))}
    if device != 'VCK5000':
        return [{**row, 'time_ms': ms}]
    runs = re.findall(r'^Run\s+\d+: ([\d.]+) ms', text, re.M)
    return [{**row, 'runs': len(runs), 'time_mean_ms': ms, 'time_min_ms': min(map(float, runs)), 'time_max_ms': max(map(float, runs)),
             'check': 'PASSED' if re.search(r'^PASSED$', text, re.M) else 'FAILED'}]


# The CSVs of the table, from the logs of a run (or the paper's)
if args.paper:
    src = PAPER_DIR
else:
    src = args.logs
    aie_logs = sorted(glob.glob(os.path.join(src, 'gemm_*.log')))
    aie_logs = [p for p in aie_logs if os.path.basename(p) != 'gemm_thor.log']
    if aie_logs:
        pd.DataFrame([r for p in aie_logs for r in parse_aie(p)]).to_csv(os.path.join(src, 'gemm_aie.csv'), index=False)
        print(', '.join(os.path.relpath(p) for p in aie_logs) + f' -> {os.path.relpath(src)}/gemm_aie.csv')
    if os.path.exists(os.path.join(src, 'gemm_thor.log')):
        pd.DataFrame(parse_thor(os.path.join(src, 'gemm_thor.log'))).to_csv(os.path.join(src, 'gemm_thor.csv'), index=False)
        print(f'{os.path.relpath(src)}/gemm_thor.log -> {os.path.relpath(src)}/gemm_thor.csv')
    for log, device in (('pm_aie', 'VCK5000'), ('pm_thor', args.device)):
        if os.path.exists(os.path.join(src, f'{log}.log')):
            pd.DataFrame(parse_pm(os.path.join(src, f'{log}.log'), device)).to_csv(os.path.join(src, f'{log}.csv'), index=False)
            print(f'{os.path.relpath(src)}/{log}.log -> {os.path.relpath(src)}/{log}.csv')


def read(name):
    for d in (src, PAPER_DIR):
        if os.path.exists(os.path.join(d, name)):
            print(f'{name}: {os.path.relpath(d)}')
            return pd.read_csv(os.path.join(d, name))
    print(f'{name}: none')
    return pd.DataFrame(columns=['format'])


def throughput(row, time_col):
    # Tera-operations per second
    return 2 * row['m'] * row['n'] * row['k'] / units.convert(row[time_col], 'ms', 's') / 1e12


def pm_throughput(df, time_col):
    # Tera-FLOP per second, 3 FLOP per position and pattern value as swpm.cu counts them
    if not len(df):
        return None
    return 3 * df['positions'].iloc[0] * df['window'].iloc[0] / units.convert(df[time_col].iloc[0], 'ms', 's') / 1e12


aie = read('gemm_aie.csv')
aie = aie[aie['mode'] == 'single'].set_index('format') if 'mode' in aie else aie.set_index('format')
thor = read('gemm_thor.csv').set_index('format')

rows = []
for fmt, (_, label, unit) in FORMATS.items():
    a = throughput(aie.loc[fmt], 'time_mean_ms') if fmt in aie.index else None
    t = throughput(thor.loc[fmt], 'time_median_ms') if fmt in thor.index else None
    rows.append([f'Dense GEMM, {label} ({unit})', f'{t:.2f}' if t else '-', f'{a:.2f}' if a else '-',
                 f'{a / t:.2f}x' if a and t else '-'])
pm_aie, pm_thor = read('pm_aie.csv'), read('pm_thor.csv')
a, t = pm_throughput(pm_aie, 'time_mean_ms'), pm_throughput(pm_thor, 'time_ms')
rows.append(['Pattern matching, FP32 (TFLOP/s)', f'{t:.2f}' if t else '-', f'{a:.2f}' if a else '-', f'{a / t:.2f}x' if a and t else '-'])
gpu = thor['device'].iloc[0] if len(thor) else 'Jetson Thor'
table = pd.DataFrame(rows, columns=['Workload', gpu, 'AIE', 'Speed-up']).set_index('Workload').rename_axis(None)
print(f'\nTable 8. AI Engine array compared to the NVIDIA {gpu}\n{table.to_string()}')
checks = [f'{fmt} {aie.loc[fmt, "check"]}' for fmt in FORMATS if 'check' in aie and fmt in aie.index]
checks += [f'pattern matching {pm_aie["check"].iloc[0]}'] if 'check' in pm_aie and len(pm_aie) else []
if checks:
    print('AI Engine result check: ' + ', '.join(checks))
