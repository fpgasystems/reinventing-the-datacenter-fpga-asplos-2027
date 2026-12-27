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

"""Builds the hardware of the reconfiguration experiment: one build per (device, app, floorplan), j at a time.

An omitted option means all its values
    python3 scripts/build_all.py -j 8 -d u55c                 # 4 floorplans x 3 apps = 12 builds
    python3 scripts/build_all.py -j 2 -d v80 -a hll -l 200 400

Each build runs cmake, make project and make bitgen in hw/builds/build_<device>_<app>_<lut_k>k (the folder the run
scripts expect), with its logs (cmake.log, project.log, bitgen.log) and a status.txt. The script returns when every
build has finished and prints a summary. Vivado (and Vitis HLS) <version> are sourced from <xilinx-dir>.
"""

import argparse
import os
import shutil
import signal
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor, as_completed

EXP_DIR = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
HW_DIR = os.path.join(EXP_DIR, 'hw')

DEVICES = ['u55c', 'v80']
APPS = ['aes', 'hll', 'dist']
LUT_KS = [200, 400, 600, 800]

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

def build(device, app, lut_k, settings, clean):
    name = f'build_{device}_{app}_{lut_k}k'
    build_dir = os.path.join(HW_DIR, 'builds', name)
    if os.path.exists(build_dir):
        if not clean:
            return name, 'FAILED', f'{build_dir} exists (use --clean to rebuild it)'
        shutil.rmtree(build_dir)
    os.makedirs(build_dir)

    script = ''.join(f'source {s} > /dev/null 2>&1\n' for s in settings)
    script += f'{CMAKE} ../.. -DFDEV_NAME={device} -DTARGET_APP={app} -DLUT_K={lut_k} > cmake.log 2>&1 || exit 1\n'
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
    parser.add_argument('-d', '--device', nargs='+', choices=DEVICES, default=DEVICES, help='default: all')
    parser.add_argument('-a', '--app', nargs='+', choices=APPS, default=APPS, help='default: all')
    parser.add_argument('-l', '--lut-k', nargs='+', type=int, choices=LUT_KS, default=LUT_KS, help='floorplan size in kLUTs, default: all')
    parser.add_argument('-j', '--jobs', type=int, default=1, help='number of builds at the same time (default: 1)')
    parser.add_argument('-v', '--vivado', default='2025.2', help='Vivado version (default: 2025.2, as in the paper)')
    parser.add_argument('--xilinx-dir', default='/tools/Xilinx', help='Xilinx tools install folder (default: /tools/Xilinx)')
    parser.add_argument('--clean', action='store_true', help='remove an existing build folder instead of failing')
    args = parser.parse_args()
    if CMAKE is None:
        sys.exit('cmake not found in PATH')

    settings = vivado_settings(args.xilinx_dir, args.vivado)
    if not settings:
        sys.exit(f'Vivado {args.vivado} not found under {args.xilinx_dir}')

    builds = [(d, a, l) for d in args.device for a in args.app for l in args.lut_k]
    print(f'{len(builds)} builds with Vivado {args.vivado}, {args.jobs} at a time', flush=True)
    for s in settings:
        print(f'  sourcing {s}', flush=True)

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
        for d, a, l in builds:
            futures.append(pool.submit(build, d, a, l, settings, args.clean))
        for future in as_completed(futures):
            result = future.result()
            results.append(result)
            print(f'[{time.strftime("%H:%M")}] {result[0]}: {result[1]} ({result[2]})', flush=True)

    print('\nSummary')
    for name, status, detail in results:
        print(f'  {name:24s} {status:7s} {detail}')
    sys.exit(0 if all(r[1] == 'DONE' for r in results) else 1)

if __name__ == '__main__':
    main()
