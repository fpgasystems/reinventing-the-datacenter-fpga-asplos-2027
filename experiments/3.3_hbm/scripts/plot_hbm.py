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

"""Fig. 3: (a) V80 HBM read throughput over the number of HBM channels (NMUs);
(b) read throughput of one NMU over the stride, per request size, for address maps A and B.

    python3 scripts/plot_hbm.py --paper   # */results/paper-src/ (paper format)
    python3 scripts/plot_hbm.py           # chan_scaling/results/hbm_scaling.csv, addr_map_stride/results/stride_*.csv
"""

import argparse
import os
import sys

import matplotlib
matplotlib.use('Agg')
import matplotlib.lines as mlines
import matplotlib.pyplot as plt
import matplotlib.ticker as ticker
import numpy as np
import pandas as pd

EXP_DIR = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.join(EXP_DIR, '..', '..', 'common', 'python'))
import plot_style as ps  # noqa: E402
import units  # noqa: E402

PEAK_PER_NMU_GBps = 12.8  # theoretical throughput of one HBM NMU
MAPS = {'coyote_block': ('Map A', '-', 'o'), 'row_bank_column_bgo': ('Map B', '--', 's')}
STRIDE_ORDER = ['sequential', 'stride_4k', 'stride_8k', 'stride_16k', 'stride_32k', 'stride_64k', 'stride_128k']
STRIDE_LABELS = ['Seq', '4K', '8K', '16K', '32K', '64K', '128K']
REQ_SIZES = [256, 512, 1024, 2048]

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('--paper', action='store_true', help='plot the data behind the paper')
args = parser.parse_args()

chan_dir = os.path.join(EXP_DIR, 'chan_scaling', 'results')
stride_dir = os.path.join(EXP_DIR, 'addr_map_stride', 'results')
if args.paper:
    # A channel count measured twice: the later row (file order) wins
    chan = (pd.read_csv(os.path.join(chan_dir, 'paper-src', 'results_hbm_scaling.csv'))
            .drop_duplicates('n_channels', keep='last'))
    # The paper's CSVs do not record the address map: file -> HBM_ADDR_MAP
    stride = pd.concat(
        pd.read_csv(os.path.join(stride_dir, 'paper-src', f'results_map_{m}.csv'))
        .rename(columns={'req_size_bytes': 'req_size_B', 'bw_avg_gbps': 'throughput_mean_GBps'})
        .assign(hbm_addr_map=addr_map)
        for m, addr_map in [('a', 'coyote_block'), ('b', 'row_bank_column_bgo')])
    name = 'hbm_fig3'
else:
    chan = pd.read_csv(os.path.join(chan_dir, 'hbm_scaling.csv'))
    stride = pd.concat(pd.read_csv(os.path.join(stride_dir, f'stride_{m}.csv')) for m in MAPS)
    name = 'hbm_fig3'
chan = chan.sort_values('n_channels')
stride['GiBps'] = units.column_to(stride[next(c for c in stride.columns if c.startswith('throughput_mean_'))], 'GiBps')

font = dict(ps.FONT_COLUMN, legend=7.5)
legend = dict(ps.LEGEND, fontsize=font['legend'], handletextpad=0.3, borderpad=0.3, labelspacing=0.15)
ps.setup()
fig, (ax_l, ax_r) = plt.subplots(1, 2, figsize=(3.5, 2.8), gridspec_kw={'width_ratios': [1.05, 0.95]})
fig.subplots_adjust(left=0.14, right=0.99, top=0.88, bottom=0.32, wspace=0.22)

# (a) Channel scaling
channels = chan['n_channels'].values
peak = units.convert(PEAK_PER_NMU_GBps, 'GBps', 'GiBps')
theory_x = np.arange(1, channels.max() + 1)
ax_l.bar(channels, chan['throughput_mean_GiBps'], color=ps.COLORS['blue'], label='Measured', zorder=3)
ax_l.plot(theory_x, peak * theory_x, color=ps.COLORS['orange'], linestyle='--', linewidth=1.3,
          marker='o', markersize=2, label='Theoretical', zorder=4)
ax_l.set_xticks([c for c in channels if c % 4 == 0])
ax_l.set_xlim(0.3, channels.max() + 0.7)
ax_l.set_xlabel('HBM channels', fontsize=font['label'])
ax_l.yaxis.set_major_locator(ticker.MultipleLocator(100))
ax_l.set_ylim(0)
ax_l.legend(loc='upper left', handlelength=1.5, **legend)
last = chan.iloc[-1]
print(f'(a) {last["n_channels"]} channels: {last["throughput_mean_GiBps"]:.2f} GiB/s '
      f'({last["throughput_mean_GiBps"] / last["n_channels"]:.2f} GiB/s per channel, theoretical {peak:.2f})')

# (b) Stride sweep
xs = np.arange(len(STRIDE_ORDER))
for i, req in enumerate(REQ_SIZES):
    for addr_map, (label, style, marker) in MAPS.items():
        rows = stride[(stride['req_size_B'] == req) & (stride['hbm_addr_map'] == addr_map)].set_index('stride_label')
        y = rows.loc[STRIDE_ORDER, 'GiBps']
        ax_r.plot(xs, y, color=ps.PALETTE[i], linestyle=style, marker=marker, markersize=2, linewidth=1.2, zorder=3)
        print(f'(b) {label} {req:4d} B: ' + ' '.join(f'{s}={v:.2f}' for s, v in zip(STRIDE_LABELS, y)) + ' GiB/s')
ax_r.set_xticks(xs)
ax_r.set_xticklabels(STRIDE_LABELS, rotation=40, ha='right', rotation_mode='anchor')
ax_r.set_xlabel('Stride', fontsize=font['label'], labelpad=1)
ax_r.set_ylim(0, 13)
ax_r.yaxis.set_major_locator(ticker.MultipleLocator(4))
ax_r.set_xlim(-0.4, len(STRIDE_ORDER) - 0.6)

# Two legends: request size (lower right) and address map (above the panel)
size_h = [mlines.Line2D([], [], color=ps.PALETTE[i], linewidth=1.2, label=f'{r}B') for i, r in enumerate(REQ_SIZES)]
map_h = [mlines.Line2D([], [], color='#444444', linestyle=style, marker=marker, markersize=2, linewidth=1.2, label=label)
         for label, style, marker in MAPS.values()]
fig.legend(handles=map_h, loc='lower center', bbox_to_anchor=(0.808, 0.895), handlelength=2.5, ncol=2,
           columnspacing=0.8, **legend)
ax_r.legend(handles=size_h, loc='lower right', bbox_to_anchor=(1.0, 0.0), handlelength=1.4, ncol=2,
            columnspacing=0.5, **legend)

fig.text(-0.01, 0.60, 'Throughput [GiB/s]', va='center', rotation='vertical', fontsize=font['label'])
for ax, lbl in [(ax_l, '(a)'), (ax_r, '(b)')]:
    ps.style_axes(ax, grid_lw=0.7, font=font)
    ax.text(0.5, -0.38, lbl, transform=ax.transAxes, ha='center', va='top', fontsize=font['label'])

for path in ps.save(fig, os.path.join(EXP_DIR, 'figures', 'paper-src' if args.paper else ''), name):
    print(path)
