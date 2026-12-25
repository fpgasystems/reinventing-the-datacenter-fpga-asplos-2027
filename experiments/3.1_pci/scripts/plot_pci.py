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

"""Fig. 1a: PCIe loopback throughput over the transfer size, one line per configuration (U55C and V80).

The VCK5000 CSV (pci_vck5000_*.csv) only feeds the VCK5000 PCIe R+W bar of Fig. 1b (3.2_ddr) and is not plotted here.

    python3 scripts/plot_pci.py --paper   # results/paper-src/*.csv -> figures/paper-src/
    python3 scripts/plot_pci.py           # results/*.csv (written by the sw benchmark, sw/build_sw/test) -> figures/
"""

import argparse
import glob
import os
import sys

import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
import pandas as pd

EXP_DIR = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.join(EXP_DIR, '..', '..', 'common', 'python'))
import plot_style as ps  # noqa: E402
import units  # noqa: E402

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('--paper', action='store_true', help='plot the data behind the paper')
args = parser.parse_args()

sub = 'paper-src' if args.paper else ''
df = pd.concat(pd.read_csv(f) for f in sorted(glob.glob(os.path.join(EXP_DIR, 'results', sub, '*.csv'))))
df = df[df['board'].isin(['u55c', 'v80'])]

font = ps.FONT_COLUMN
markers = ['o', 's', '^', 'D']
ps.setup()
fig, ax = plt.subplots(figsize=(3.5, 2.4))
for i, ((board, gen, devices), rows) in enumerate(df.groupby(['board', 'pcie_gen', 'devices'])):
    rows = rows.sort_values('size_B')
    lanes = f'Gen{gen}x{16 // devices}'
    label = f'{board.upper()} [{lanes if devices == 1 else f"{devices}×{lanes}"}]'
    ax.plot(rows['size_B'], rows['throughput_mean_GiBps'], color=ps.PALETTE[i], marker=markers[i],
            linewidth=1.6, markersize=4, label=label, zorder=3)
    last = rows.iloc[-1]
    print(f'{label}: {last["throughput_mean_GiBps"]:.2f} GiB/s at {units.convert(last["size_B"], "B", "MiB"):g} MiB')
ax.set_xscale('log', base=2)
ax.set_xticks([2**k for k in range(8, 23, 4)])
ax.set_xlabel('Transfer Size [B]', fontsize=font['label'])
ax.set_ylabel('Throughput [GiB/s]', fontsize=font['label'])
ax.set_ylim(bottom=0)
ax.legend(fontsize=font['legend'], **ps.LEGEND)
ps.style_axes(ax, font=font)
fig.tight_layout()
for path in ps.save(fig, os.path.join(EXP_DIR, 'figures', sub), 'pci_throughput'):
    print(path)
