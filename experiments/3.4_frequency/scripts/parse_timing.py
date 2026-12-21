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

"""Parse finished builds into one CSV row per build (written to stdout).

Searches the given directories for build_<device>_<app>_<tag> folders (tag: Vivado
version, run<N>, seed, ...); builds without reports/shell_timing_summary.rpt (running
or failed) are listed on stderr. Settings come from each build's base.tcl; effort is
high for BUILD_OPT=1, low otherwise.

--paper re-reads the WNS of the paper builds from their timing reports in
results/paper-src/timing-reports/<study>/.../build_*/shell_timing_summary.rpt; the settings of
each build (device, effort, regions, clocks, seed) are taken from results/paper-src/<study>.csv.

Usage: parse_timing.py <dir> [<dir> ...] > timing.csv
       parse_timing.py --paper <vivado_versions|design_randomness> > timing.csv
"""

import argparse
import csv
import re
import sys
from pathlib import Path

FIELDS = ['build', 'device', 'app', 'effort', 'vivado_version', 'n_regions', 'sclk_MHz', 'aclk_MHz',
          'random_var', 'wns_ns']
EXP_DIR = Path(__file__).resolve().parent.parent
PAPER_DIR = EXP_DIR / 'results' / 'paper-src' / 'timing-reports'


def parse_wns(rpt):
    # Design Timing Summary: header, dashes, then the values (WNS is the first column)
    lines = rpt.splitlines()
    hdr = next(i for i, l in enumerate(lines) if 'WNS(ns)' in l and 'TNS(ns)' in l)
    return float(lines[hdr + 2].split()[0])


def parse_build(name, rpt_path, base_path):
    rpt = rpt_path.read_text()
    cfg = dict(re.findall(r'^set cfg\((\w+)\)\s+(\S+)', base_path.read_text(), re.M))
    app = name.split('_', 2)[2].rsplit('_', 1)[0]
    return {
        'build': name,
        'device': cfg['fdev'],
        'app': app,
        'effort': 'high' if cfg['build_opt'] == '1' else 'low',
        'vivado_version': re.search(r'Tool Version\s*:\s*Vivado v\.(\S+)', rpt).group(1),
        'n_regions': cfg['n_reg'],
        'sclk_MHz': cfg['sclk_f'],
        'aclk_MHz': cfg['aclk_f'],
        'random_var': cfg.get('random_var', ''),
        'wns_ns': parse_wns(rpt),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('dirs', nargs='*', type=Path, help='directories containing build_* folders')
    parser.add_argument('--paper', choices=['vivado_versions', 'design_randomness'],
                        help='parse the paper builds of this study instead')
    args = parser.parse_args()
    if not args.paper and not args.dirs:
        parser.error('give build directories or --paper')

    writer = csv.DictWriter(sys.stdout, fieldnames=FIELDS)
    writer.writeheader()
    if args.paper:
        # One row per paper build: settings from the paper CSV, WNS from the build's timing report
        with open(EXP_DIR / 'results' / 'paper-src' / f'{args.paper}.csv') as f:
            rows = list(csv.DictReader(f))
        for row in rows:
            # vivado_versions: one folder per effort level (the build names repeat across them)
            effort_dir = f"{row['effort']}_effort" if args.paper == 'vivado_versions' else ''
            rpt_path = PAPER_DIR / args.paper / effort_dir / row['build'] / 'shell_timing_summary.rpt'
            row['wns_ns'] = parse_wns(rpt_path.read_text())
            writer.writerow(row)
    else:
        for d in args.dirs:
            for base in sorted(d.glob('build_*/base.tcl')):
                rpt_path = base.parent / 'reports' / 'shell_timing_summary.rpt'
                if rpt_path.exists():
                    writer.writerow(parse_build(base.parent.name, rpt_path, base))
                else:
                    print(f'{base.parent}: no timing report', file=sys.stderr)


if __name__ == '__main__':
    main()
