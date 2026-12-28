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


"""Tables 5, 6 and 7: memory bandwidth and latency (tinymembench, multichase, multiload) and meabo on the Arm cores.

    python3 scripts/parse_arm.py            # results/*.log (run_arm.py) -> results/*.csv, then Tables 5-7
    python3 scripts/parse_arm.py --paper    # Tables 5-7 from results/paper-src/*.csv

The logs of a run (tinymembench.log, multichase.log, meabo.log in --logs) are converted to one CSV per benchmark in the
same folder, with --device in every row. The tables have a column per device; a device without rows there (e.g., the
BlueField-2) is taken from results/paper-src/. Values as in the paper:
- Table 5: tinymembench 'standard memcpy' and 'standard memset', and a single random read in 64 MiB without huge pages.
- Table 6: the mean of the pointer-chase samples of multichase, and the mean of the multiload samples with the most threads.
- Table 7: the duration of each meabo phase and their sum.
"""

import argparse
import os
import re
import sys

import pandas as pd

EXP_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
PAPER_DIR = os.path.join(EXP_DIR, 'results', 'paper-src')
sys.path.insert(0, os.path.join(EXP_DIR, '..', '..', 'common', 'python'))
import units  # noqa: E402

DEVICES = ['VCK5000', 'BlueField-2']
PHASES = ['1. FP/int (local)', '2. Vector mul+add', '3. Scalar add/reduce', '4. Vector add', '5. Vector add (indirect)',
          '6. Sparse mat-vec', '7. Linked-list traversal', '8. Electrostatic force', '9. Palindrome', '10. Random access']

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('--paper', action='store_true', help='print the tables from results/paper-src/ (no logs are read)')
parser.add_argument('--logs', default=os.path.join(EXP_DIR, 'results'), help='folder of the logs and CSVs (default: results/)')
parser.add_argument('--device', default='VCK5000', help='device of the logs (default: VCK5000)')
args = parser.parse_args()


def read_log(name):
    path = os.path.join(args.logs, name)
    if not os.path.exists(path):
        sys.exit(f'Error: no {os.path.relpath(path)}; run scripts/run_arm.py (or run_bf2.sh) first, or use --paper')
    with open(path) as f:
        return f.read()


def parse_tinymembench(text):
    # The first latency table is without huge pages (MADV_NOHUGEPAGE)
    return pd.DataFrame([{
        'device': args.device, 'threads': 1,
        'memcpy_MBps': float(re.search(r'standard memcpy\s*:\s*([\d.]+) MB/s', text).group(1)),
        'memset_MBps': float(re.search(r'standard memset\s*:\s*([\d.]+) MB/s', text).group(1)),
        'random_read_64MiB_ns': float(re.search(r'^\s*67108864 :\s*([\d.]+) ns', text, re.M).group(1)),
    }])


def parse_multichase(text):
    # One block per command; the pointer chase prints one row per sample ('<thread 0> avg=<mean of the threads>')
    chase, load = [], []
    for block in re.split(r'^\S*[#$] ', text, flags=re.M)[1:]:
        memory_MiB = float(re.search(r'total_memory = \d+ \(([\d.]+) MiB\)', block).group(1))
        threads = int(re.search(r'nr_threads = (\d+)', block).group(1))
        if 'memload = ' in block:  # multiload
            name = re.search(r'memload = (\S+)', block).group(1)
            for i, v in enumerate(re.findall(r'Total\(MiB/s\)=([\d.]+)', block)):
                load.append({'device': args.device, 'load': name, 'threads': threads, 'memory_MiB': memory_MiB,
                             'sample': i, 'throughput_MiBps': float(v)})
        else:
            for i, v in enumerate(re.findall(r'^\s*[\d.]+\s+avg=([\d.]+)', block, re.M)):
                chase.append({'device': args.device, 'threads': threads, 'memory_MiB': memory_MiB,
                              'sample': i, 'latency_ns': float(v)})
    return pd.DataFrame(chase), pd.DataFrame(load)


def parse_meabo(text):
    cores = int(re.search(r'Number of cpus (\d+)', text).group(1))
    return pd.DataFrame([{'device': args.device, 'cores': cores, 'phase': int(p), 'duration_ns': int(ns)}
                         for p, ns in re.findall(r'Phase (\d+) duration \(ns\): (\d+)', text)])


# The CSVs of the tables, from the logs of a run (or the paper's)
if args.paper:
    src = PAPER_DIR
else:
    src = args.logs
    chase, load = parse_multichase(read_log('multichase.log'))
    for name, df in [('tinymembench', parse_tinymembench(read_log('tinymembench.log'))), ('multichase', chase),
                     ('multiload', load), ('meabo', parse_meabo(read_log('meabo.log')))]:
        df.to_csv(os.path.join(src, f'{name}.csv'), index=False)
    print(f'{os.path.relpath(src)}/*.log -> {os.path.relpath(src)}/{{tinymembench,multichase,multiload,meabo}}.csv')

data = {}
for name in ['tinymembench', 'multichase', 'multiload', 'meabo']:
    df = pd.read_csv(os.path.join(src, f'{name}.csv'))
    if src != PAPER_DIR:
        paper = pd.read_csv(os.path.join(PAPER_DIR, f'{name}.csv'))
        df = pd.concat([df, paper[~paper['device'].isin(df['device'])]])
    data[name] = df
present = list(dict.fromkeys(data['tinymembench']['device']))
devices = [d for d in DEVICES if d in present] + [d for d in present if d not in DEVICES]


def show(title, rows, notes=()):
    table = pd.DataFrame(rows, columns=[''] + devices).set_index('').rename_axis(None)
    print(f'\n{title}\n{table.to_string()}')
    for n in notes:
        print(n)


# Table 5: tinymembench, one thread
t = data['tinymembench'].set_index('device')
show('Table 5. tinymembench single-thread memory bandwidth and latency', [
    ['Copy bandwidth (GB/s)'] + [f"{units.convert(t.loc[d, 'memcpy_MBps'], 'MBps', 'GBps'):.1f}" for d in devices],
    ['Fill bandwidth (GB/s)'] + [f"{units.convert(t.loc[d, 'memset_MBps'], 'MBps', 'GBps'):.1f}" for d in devices],
    ['Random-read latency (ns)'] + [f"{t.loc[d, 'random_read_64MiB_ns']:.0f}" for d in devices]])

# Table 6: pointer chase (one thread) and multiload with all cores
chase = data['multichase'].groupby('device')['latency_ns'].mean()
load = data['multiload']
load = load[load['threads'] == load.groupby('device')['threads'].transform('max')]
load = load.groupby(['device', 'load']).agg(threads=('threads', 'first'), throughput_MiBps=('throughput_MiBps', 'mean'))
show('Table 6. multichase pointer-chase latency and sustained multiload bandwidth', [
    ['Pointer-chase latency (ns)'] + [f'{chase[d]:.0f}' for d in devices],
    ['Sustained copy bandwidth (GB/s)']
    + [f"{units.convert(load.loc[(d, 'memcpy-libc'), 'throughput_MiBps'], 'MiBps', 'GBps'):.1f}" for d in devices],
    ['Sustained fill bandwidth (GB/s)']
    + [f"{units.convert(load.loc[(d, 'memset-libc'), 'throughput_MiBps'], 'MiBps', 'GBps'):.1f}" for d in devices]],
    ['multiload threads: ' + ', '.join(f"{d} {load.loc[(d, 'memcpy-libc'), 'threads']}" for d in devices)])

# Table 7: meabo, all cores
m = data['meabo'].pivot(index='phase', columns='device', values='duration_ns')
seconds = units.convert(m, 'ns', 's')
cores = data['meabo'].groupby('device')['cores'].first()
show('Table 7. meabo per-phase runtime (s)',
     [[name] + [f'{seconds.loc[p, d]:.1f}' for d in devices] for p, name in enumerate(PHASES, 1)]
     + [['Total'] + [f'{seconds[d].sum():.1f}' for d in devices]],
     ['meabo cores: ' + ', '.join(f'{d} {cores[d]}' for d in devices)])
