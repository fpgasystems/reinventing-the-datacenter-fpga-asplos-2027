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

"""Fig. 7: partial image sizes (stacked bars, left axis) and compression ratio (lines, right axis).

    python3 scripts/plot_bitstream_sizes.py --paper   # results/paper-src/sizes.csv
    python3 scripts/plot_bitstream_sizes.py           # results/sizes.csv (extract_sizes.py)

Bars: mean size over the three apps; dark = compressed size, light = savings (total height = uncompressed size).
Lines: compression ratio = mean uncompressed size / mean compressed size.
"""

import argparse
import os
import sys

import matplotlib
matplotlib.use('Agg')
import matplotlib.lines as mlines
import matplotlib.patches as mpatches
import matplotlib.patheffects as pe
import matplotlib.pyplot as plt
import numpy as np
import pandas as pd

EXP_DIR = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.join(EXP_DIR, '..', '..', 'common', 'python'))
import plot_style as ps  # noqa: E402
import units  # noqa: E402

# (device, compressed colour, savings colour, marker)
DEVICES = [('u55c', ps.COLORS['blue'], ps.LIGHT['blue'], 'o'), ('v80', ps.COLORS['orange'], ps.LIGHT['orange'], '^')]
LUT_KS = [200, 400, 600, 800]
BAR_WIDTH = 0.32
BAR_OFFSETS = [-0.2, 0.2]
X = np.arange(len(LUT_KS))

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('--paper', action='store_true', help='plot the data behind the paper')
args = parser.parse_args()

sizes = pd.read_csv(os.path.join(EXP_DIR, 'results', 'paper-src' if args.paper else '', 'sizes.csv'))
sizes['size_MiB'] = units.convert(sizes['size_B'], 'B', 'MiB')
mean = sizes.groupby(['device', 'compressed', 'lut_k'])['size_MiB'].mean()
stats = pd.DataFrame({'compressed_MiB': mean.xs(True, level='compressed'),
                      'uncompressed_MiB': mean.xs(False, level='compressed')})
stats['ratio'] = stats['uncompressed_MiB'] / stats['compressed_MiB']
print(stats.round(3).to_string())

ps.setup()
fig, ax_size = plt.subplots(figsize=(6, 3.8))
fig.subplots_adjust(left=0.13, right=0.84, top=0.80, bottom=0.12)
ax_ratio = ax_size.twinx()

for i, (device, color, savings_color, marker) in enumerate(DEVICES):
    s = stats.loc[device].reindex(LUT_KS)
    ax_size.bar(X + BAR_OFFSETS[i], s['compressed_MiB'], BAR_WIDTH, color=color, edgecolor='none', alpha=0.7, zorder=3)
    ax_size.bar(X + BAR_OFFSETS[i], s['uncompressed_MiB'] - s['compressed_MiB'], BAR_WIDTH, bottom=s['compressed_MiB'],
                color=savings_color, edgecolor='none', alpha=0.7, zorder=3)
    ax_ratio.plot(X, s['ratio'], color=color, linestyle='-', marker=marker, markersize=7, linewidth=2.0, zorder=5,
                  path_effects=[pe.withStroke(linewidth=4, foreground='white')])

ax_size.set_xticks(X)
ax_size.set_xticklabels([str(k) for k in LUT_KS])
ax_size.set_xlabel('kLUTs', fontsize=ps.FONT['label'])
ax_size.set_ylabel('Bitstream size [MiB]', fontsize=ps.FONT['label'])
ax_size.set_xlim(X[0] - 0.5, X[-1] + 0.5)
ax_size.set_ylim(0, 130)
ps.style_axes(ax_size, hide=('top',))
ax_ratio.set_ylabel('Compression ratio', fontsize=ps.FONT['label'])
ax_ratio.set_ylim(0, 13)
ps.style_axes(ax_ratio, hide=('top',), grid=False, tick_axis='y')

fig.legend(handles=[mpatches.Patch(facecolor=c, edgecolor='none', alpha=0.7)
                    for c in (ps.COLORS['blue'], ps.COLORS['orange'], ps.LIGHT['blue'], ps.LIGHT['orange'])],
           labels=['U55C compressed', 'V80 compressed', 'U55C uncompressed', 'V80 uncompressed'],
           loc='lower center', bbox_to_anchor=(0.48, 0.79), ncol=2, fontsize=ps.FONT['legend'], **ps.LEGEND,
           handlelength=1.6, handletextpad=0.35, borderpad=0.35, labelspacing=0.2, columnspacing=0.8)
ax_size.legend(handles=[mpatches.Patch(facecolor='#666666', edgecolor='none', alpha=0.7),
                        mlines.Line2D([], [], color='#666666', linestyle='-', marker='o', markersize=7, linewidth=2.0)],
               labels=['bar: size [MiB]', 'line: compr. ratio'], loc='upper left', bbox_to_anchor=(0.01, 0.99),
               ncol=1, fontsize=ps.FONT['legend'], **ps.LEGEND, handlelength=1.6, handletextpad=0.35, borderpad=0.35,
               labelspacing=0.2)

for path in ps.save(fig, os.path.join(EXP_DIR, 'figures', 'paper-src' if args.paper else ''), 'reconfiguration_bitstream_size'):
    print(f'Saved {path}')
