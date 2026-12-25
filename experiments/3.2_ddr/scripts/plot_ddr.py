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

"""Fig. 1b: V80 and VCK5000 peak throughput of DDR vs PCIe (host memory) for RD, WR and R+W, in GiB/s.

Reads throughput.csv (board,mem,mode,throughput_GiBps; one row per bar, the latest row wins), written by the benchmarks:
v80/rd_wr (DDR; host = PCIe RD/WR on the Coyote Example 7 bitstream), v80/loopback (V80 DDR R+W) and vck5000/card_bench
(VCK5000 DDR RD/WR/R+W). The PCIe R+W bars (mem=host, mode=loopback) are the host loopback of 3.1_pci: without --paper they
are taken from 3.1_pci/results/pci_<board>_gen4_1dev.csv (its peak), since no benchmark of this experiment measures them.
Layout of the paper's Fig. 1 panel (b); a board is drawn if it has rows, a missing bar is left empty.

    python3 scripts/plot_ddr.py --paper   # results/paper-src/throughput.csv -> figures/paper-src/
    python3 scripts/plot_ddr.py           # results/throughput.csv + 3.1_pci/results/pci_<board>_gen4_1dev.csv -> figures/
"""

import argparse
import os
import sys

import matplotlib
matplotlib.use('Agg')
import matplotlib.patches as mpatches
import matplotlib.pyplot as plt
import matplotlib.ticker as ticker
import numpy as np
import pandas as pd

EXP_DIR = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
PCI_DIR = os.path.join(EXP_DIR, '..', '3.1_pci', 'results')
sys.path.insert(0, os.path.join(EXP_DIR, '..', '..', 'common', 'python'))
import plot_style as ps  # noqa: E402

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('--paper', action='store_true', help='plot the data behind the paper')
args = parser.parse_args()

df = pd.read_csv(os.path.join(EXP_DIR, 'results', 'paper-src' if args.paper else '', 'throughput.csv'))
bars = df.drop_duplicates(['board', 'mem', 'mode'], keep='last').set_index(['board', 'mem', 'mode'])['throughput_GiBps']
boards = [board for board in ('v80', 'vck5000') if board in df['board'].values]
if not args.paper:
    for board in boards:
        pci_csv = os.path.join(PCI_DIR, f'pci_{board}_gen4_1dev.csv')
        if os.path.exists(pci_csv):
            bars[(board, 'host', 'loopback')] = pd.read_csv(pci_csv)['throughput_mean_GiBps'].max()

# Paper Fig. 1 (b): colour = device, hatch = memory type (DDR solid, PCIe hatched)
modes = ['rd', 'wr', 'loopback']
series = [('v80', 'ddr', 'V80 DDR', ps.COLORS['orange'], ''), ('v80', 'host', 'V80 PCIe', ps.COLORS['orange'], '///'),
          ('vck5000', 'ddr', 'VCK5000 DDR', ps.COLORS['green'], ''), ('vck5000', 'host', 'VCK5000 PCIe', ps.COLORS['green'], '///')]
bar_width = 0.25
x_centres = np.arange(len(modes)) * 1.25
offsets = (np.arange(4) - 1.5) * bar_width  # the paper's 4 slots per group; the VCK5000 slots stay empty without its rows

font = ps.FONT_COLUMN
ps.setup()
fig, ax = plt.subplots(figsize=(1.75, 2.8))
fig.subplots_adjust(left=0.30, right=0.97, top=0.70, bottom=0.21)
for off, (board, mem, label, color, hatch) in zip(offsets, series):
    if board not in boards:
        continue
    values = [bars.get((board, mem, mode), np.nan) for mode in modes]
    ax.bar(x_centres + off, values, bar_width, color=color, hatch=hatch,
           edgecolor='white' if hatch else 'none', linewidth=0.5, label=label, zorder=3)
    print(f'{label}: ' + ', '.join(f'{mode} {v:.2f}' for mode, v in zip(modes, values)) + ' GiB/s')
ax.set_xticks(x_centres)
ax.set_xticklabels(['RD', 'WR', 'R+W'])
ax.set_ylim(0, max(85, 1.05 * bars.max()))  # the paper's 85 unless a bar is higher
ax.yaxis.set_major_locator(ticker.MultipleLocator(25))
ax.set_xlabel('Operation\n(b)', fontsize=font['label'])
ax.set_ylabel('Throughput [GiB/s]', fontsize=font['label'])
ps.style_axes(ax, font=font)
# Filled column by column (ncol=2): V80 / DDR, then VCK5000 / PCIe as in the paper; without VCK5000, V80 / DDR, then PCIe
handles = [
    mpatches.Patch(facecolor=ps.COLORS['orange'], edgecolor='none', label='V80'),
    mpatches.Patch(facecolor=ps.EDGE, edgecolor='#666666', linewidth=0.5, label='DDR'),
]
if 'vck5000' in boards:
    handles.append(mpatches.Patch(facecolor=ps.COLORS['green'], edgecolor='none', label='VCK5000'))
handles.append(mpatches.Patch(facecolor=ps.EDGE, edgecolor='white', hatch='///', linewidth=0.5, label='PCIe'))
ax.legend(handles=handles, loc='center', bbox_to_anchor=(0.5, 1.22), ncol=2, fontsize=font['legend'],
          handlelength=1.4, handletextpad=0.35, borderpad=0.35, labelspacing=0.2, **ps.LEGEND)
for path in ps.save(fig, os.path.join(EXP_DIR, 'figures', 'paper-src' if args.paper else ''), 'ddr_throughput'):
    print(path)
