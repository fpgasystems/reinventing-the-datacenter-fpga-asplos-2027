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

"""Table 4: draws N random 32-bit RANDOM_VAR values and builds one app with each of them, j at a time.

    python3 scripts/build_design_randomness.py -a perf_local -n 10 -j 5              # U55C and V80, 10 values = 20 builds
    python3 scripts/build_design_randomness.py -a aes_encryption -e high -n 4 -d v80 -j 4

The values are uniform in 1 .. 2^32-1 (0 is the baseline); --rng-seed makes them reproducible. They are written to
design_randomness/hw/builds/seeds_<app>_<date-time>.csv (columns: device, app, effort, run, random_var). Each build
runs cmake, make project and make bitgen in design_randomness/hw/builds/build_<device>_<app>_<effort>-<random_var>
(the folder parse_timing.py expects), with its logs (cmake.log, project.log, bitgen.log) and a status.txt. The script
returns when every build has finished and prints a summary. --paper-exact builds on the paper's Coyote (run
scripts/setup_exact_coyote.sh first).
"""

import argparse
import csv
import os
import random
import shutil
import signal
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor, as_completed

EXP_DIR = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
BUILDS_DIR = os.path.join(EXP_DIR, 'design_randomness', 'hw', 'builds')

APPS = ['perf_local', 'aes_encryption']
EFFORTS = ['high', 'low']
DEVICES = ['u55c', 'v80']
PAPER_EFFORT = {'perf_local': 'high', 'aes_encryption': 'low'}

# The system cmake, resolved before sourcing the Xilinx tools: some versions (e.g. Vitis 2023.2) put an old cmake first in PATH
CMAKE = shutil.which('cmake')

running = {}        # build name -> child process, for clean-up on Ctrl+C
lock = threading.Lock()

def vivado_settings(xilinx_dir, version):
    # Vivado and Vitis HLS; 2025.1 onwards install under <xilinx-dir>/<version>
    candidates = [
        f'{xilinx_dir}/{version}/Vivado/settings64.sh',
        f'{xilinx_dir}/Vivado/{version}/settings64.sh',
        f'{xilinx_dir}/{version}/Vitis/settings64.sh',
        f'{xilinx_dir}/Vitis/{version}/settings64.sh',
        f'{xilinx_dir}/Vitis_HLS/{version}/settings64.sh',
    ]
    return [c for c in candidates if os.path.isfile(c)]

def build(device, app, effort, random_var, settings, paper_exact, clean):
    name = f'build_{device}_{app}_{effort}-{random_var}'
    build_dir = os.path.join(BUILDS_DIR, name)
    if os.path.exists(build_dir):
        if not clean:
            return name, 'FAILED', f'{build_dir} exists (use --clean to rebuild it)'
        shutil.rmtree(build_dir)
    os.makedirs(build_dir)

    script = ''.join(f'source {s} > /dev/null 2>&1\n' for s in settings)
    script += (f'{CMAKE} ../.. -DFDEV_NAME={device} -DTARGET_APP={app} -DEFFORT={effort} -DRANDOM_VAR={random_var} '
               f'-DPAPER_EXACT={int(paper_exact)} > cmake.log 2>&1 || exit 1\n')
    script += 'make project > project.log 2>&1 || exit 2\n'
    script += 'make bitgen > bitgen.log 2>&1 || exit 3\n'

    start = time.time()
    with open(os.path.join(build_dir, 'status.txt'), 'w') as f:
        f.write(f'start {time.strftime("%Y-%m-%d %H:%M:%S")}\n')

    # A new session per build, so Ctrl+C can stop the build and every tool it started
    proc = subprocess.Popen(['bash', '-c', script], cwd=build_dir, start_new_session=True)
    with lock:
        running[name] = proc
    rc = proc.wait()
    with lock:
        running.pop(name, None)

    step = {1: 'cmake (cmake.log)', 2: 'make project (project.log)', 3: 'make bitgen (bitgen.log)'}.get(rc, f'exit code {rc}')
    hours = (time.time() - start) / 3600
    with open(os.path.join(build_dir, 'status.txt'), 'a') as f:
        f.write(f'end {time.strftime("%Y-%m-%d %H:%M:%S")} rc {rc} ({hours:.1f} h)\n')
    if rc == 0:
        return name, 'DONE', f'{hours:.1f} h'
    return name, 'FAILED', f'{step}, {hours:.1f} h'

def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('-a', '--app', required=True, choices=APPS)
    parser.add_argument('-e', '--effort', choices=EFFORTS,
                        help='default: that of the paper builds (high for perf_local, low for aes_encryption)')
    parser.add_argument('-n', type=int, default=10, help='number of RANDOM_VAR values (default: 10, as in the paper)')
    parser.add_argument('-d', '--device', nargs='+', choices=DEVICES, default=DEVICES, help='default: all')
    parser.add_argument('-j', '--jobs', type=int, default=1, help='number of builds at the same time (default: 1)')
    parser.add_argument('--rng-seed', type=int, help='seed of the random generator (default: none, new values every time)')
    parser.add_argument('-v', '--vivado', default='2025.2', help='Vivado version (default: 2025.2, as in the paper)')
    parser.add_argument('--paper-exact', action='store_true', help="build on the paper's Coyote (default: the Coyote of this artifact)")
    parser.add_argument('--xilinx-dir', default='/tools/Xilinx', help='Xilinx tools install folder (default: /tools/Xilinx)')
    parser.add_argument('--clean', action='store_true', help='remove an existing build folder instead of failing')
    args = parser.parse_args()
    if CMAKE is None:
        sys.exit('cmake not found in PATH')

    effort = args.effort or PAPER_EFFORT[args.app]
    settings = vivado_settings(args.xilinx_dir, args.vivado)
    if not settings:
        sys.exit(f'Vivado {args.vivado} not found under {args.xilinx_dir}')
    if args.paper_exact and not os.path.isdir(os.path.join(EXP_DIR, 'paper_coyote', 'design_randomness')):
        sys.exit("The paper's Coyote is missing: run scripts/setup_exact_coyote.sh first")

    rng = random.Random(args.rng_seed)
    values = [rng.randint(1, 2**32 - 1) for _ in range(args.n)]
    os.makedirs(BUILDS_DIR, exist_ok=True)
    seeds_csv = os.path.join(BUILDS_DIR, f'seeds_{args.app}_{time.strftime("%Y-%m-%d_%H%M%S")}.csv')
    with open(seeds_csv, 'w', newline='') as f:
        writer = csv.writer(f)
        writer.writerow(['device', 'app', 'effort', 'run', 'random_var'])
        for d in args.device:
            for run, value in enumerate(values, 1):
                writer.writerow([d, args.app, effort, run, value])

    builds = [(d, value) for d in args.device for value in values]
    coyote = "the paper's Coyote" if args.paper_exact else 'the Coyote of this artifact'
    print(f'{len(builds)} builds of {args.app} ({effort} effort) with Vivado {args.vivado} on {coyote}, {args.jobs} at a time', flush=True)
    print(f'RANDOM_VAR values: {seeds_csv}', flush=True)

    def on_signal(signum, frame):
        print('\nStopping all builds', flush=True)
        with lock:
            for proc in running.values():
                os.killpg(proc.pid, signal.SIGTERM)
        sys.exit(1)
    signal.signal(signal.SIGINT, on_signal)
    signal.signal(signal.SIGTERM, on_signal)

    results = []
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        futures = []
        for d, value in builds:
            futures.append(pool.submit(build, d, args.app, effort, value, settings, args.paper_exact, args.clean))
        for future in as_completed(futures):
            result = future.result()
            results.append(result)
            print(f'[{time.strftime("%H:%M")}] {result[0]}: {result[1]} ({result[2]})', flush=True)

    print('\nSummary')
    for name, status, detail in results:
        print(f'  {name:50s} {status:7s} {detail}')
    sys.exit(0 if all(r[1] == 'DONE' for r in results) else 1)

if __name__ == '__main__':
    main()
