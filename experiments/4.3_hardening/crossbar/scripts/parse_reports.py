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

"""Collects the Fig. 6 columns from the builds of run_sweep.sh.

    python3 scripts/parse_reports.py

Reads builds/w<W>_n<N>/ and writes results/dict_sweep_utilization.csv with the columns of
results/paper-src/dict_sweep_utilization.csv (same names, order and format), so the two can be easily compared.

Column sources (files in the build directory):
  luts, registers, bram_tiles, uram    reports/config_0/user_synthed_c0_0.rpt (vFPGA after synthesis)
  congestion_level                     build.log: highest level in route_design's congestion messages, else 0
  wns_ns                               reports/shell_timing_summary.rpt: design WNS
  routing_vert_pct, routing_horiz_pct  build.log: last "Global Vertical/Horizontal Routing Utilization"
  impl_luts, impl_registers            reports/utilization_hier.rpt: inst_user_wrapper_0
  xbar_luts, xbar_registers            reports/utilization_hier.rpt: inst_pre_crossbar + inst_post_crossbar
  *_pct                                count / available CLB LUTs or registers in reports/shell_utilization.rpt x 100
  route_delay_pct                      reports/timing_user.rpt: route share of the data path delay
"""

import csv
import glob
import os
import re

EXP_DIR = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))

COLUMNS = ['value_width', 'num_ports', 'luts', 'registers', 'bram_tiles', 'uram', 'congestion_level',
           'wns_ns', 'routing_vert_pct', 'routing_horiz_pct', 'impl_luts', 'impl_registers',
           'impl_luts_pct', 'impl_registers_pct', 'xbar_luts', 'xbar_registers', 'xbar_luts_pct',
           'xbar_registers_pct', 'route_delay_pct']


def table_row(text, name):
    """Cells of the first table row with this name, e.g. '| CLB LUTs* | 17885 | 0 | 0 | 1303680 | 1.37 |'."""
    for line in text.splitlines():
        cells = [c.strip() for c in line.split('|')]
        if len(cells) > 2 and cells[1].rstrip('*') == name:
            return cells
    raise ValueError(f'row {name!r} not found')


def hier_row(text, instance):
    """Total LUTs and FFs of an instance in a report_utilization -hierarchical report."""
    header = None
    for line in text.splitlines():
        cells = [c.strip() for c in line.split('|')]
        if 'Instance' in cells and 'Total LUTs' in cells:
            header = cells
        elif header and len(cells) == len(header) and cells[1] == instance:
            return int(cells[header.index('Total LUTs')]), int(cells[header.index('FFs')])
    raise ValueError(f'instance {instance!r} not found')


rows = []
for build in sorted(glob.glob(os.path.join(EXP_DIR, 'builds', 'w*_n*'))):
    if not os.path.exists(os.path.join(build, 'reports', 'timing_user.rpt')):  # written last by run_sweep.sh
        print(f'skip {build}: no reports/timing_user.rpt')
        continue
    width, ports = re.fullmatch(r'w(\d+)_n(\d+)', os.path.basename(build)).groups()
    with open(os.path.join(build, 'reports', 'config_0', 'user_synthed_c0_0.rpt')) as f:
        synth = f.read()
    with open(os.path.join(build, 'reports', 'shell_utilization.rpt')) as f:
        util = f.read()
    with open(os.path.join(build, 'reports', 'utilization_hier.rpt')) as f:
        hier = f.read()
    with open(os.path.join(build, 'reports', 'shell_timing_summary.rpt')) as f:
        timing = f.read()
    with open(os.path.join(build, 'reports', 'timing_user.rpt')) as f:
        timing_user = f.read()
    with open(os.path.join(build, 'build.log'), errors='replace') as f:
        log = f.read()

    row = {'value_width': width, 'num_ports': ports}
    row['luts'] = table_row(synth, 'CLB LUTs')[2]
    row['registers'] = table_row(synth, 'CLB Registers')[2]
    row['bram_tiles'] = table_row(synth, 'Block RAM Tile')[2]
    row['uram'] = table_row(synth, 'URAM')[2]
    row['congestion_level'] = max([int(n) for n in re.findall(r'congestion is level (\d+)', log)], default=0)
    # Design WNS: first value under the "Design Timing Summary" header
    row['wns_ns'] = re.search(r'Design Timing Summary.*?-------\s+-------.*?\n\s+(-?[\d.]+)', timing, re.S).group(1)
    row['routing_vert_pct'] = re.findall(r'Global Vertical Routing Utilization\s+=\s+([\d.]+) %', log)[-1]
    row['routing_horiz_pct'] = re.findall(r'Global Horizontal Routing Utilization\s+=\s+([\d.]+) %', log)[-1]

    luts_available = int(table_row(util, 'CLB LUTs')[5])
    registers_available = int(table_row(util, 'CLB Registers')[5])
    row['impl_luts'], row['impl_registers'] = hier_row(hier, 'inst_user_wrapper_0')
    row['impl_luts_pct'] = f'{100 * row["impl_luts"] / luts_available:.3f}'
    row['impl_registers_pct'] = f'{100 * row["impl_registers"] / registers_available:.3f}'
    pre_luts, pre_registers = hier_row(hier, 'inst_pre_crossbar')
    post_luts, post_registers = hier_row(hier, 'inst_post_crossbar')
    row['xbar_luts'] = pre_luts + post_luts
    row['xbar_registers'] = pre_registers + post_registers
    row['xbar_luts_pct'] = f'{100 * row["xbar_luts"] / luts_available:.3f}'
    row['xbar_registers_pct'] = f'{100 * row["xbar_registers"] / registers_available:.3f}'
    row['route_delay_pct'] = re.search(r'Data Path Delay:.*route [\d.]+ns \(([\d.]+)%\)', timing_user).group(1)
    rows.append(row)

rows.sort(key=lambda r: (int(r['value_width']), int(r['num_ports'])))
path = os.path.join(EXP_DIR, 'results', 'dict_sweep_utilization.csv')
with open(path, 'w', newline='') as f:
    writer = csv.DictWriter(f, fieldnames=COLUMNS)  # \r\n line ends, as in results/paper-src/
    writer.writeheader()
    writer.writerows(rows)
print(f'{path}: {len(rows)} points')
