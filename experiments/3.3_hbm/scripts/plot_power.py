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

"""Fig. 4: (a) peak HBM bandwidth over time, (b) energy efficiency (bars) and power (line) under
bidirectional memory load (xbtest simultaneous_wr_rd on FPGAs, D2D copy on GPUs).

    python3 scripts/plot_power.py --paper   # power_efficiency/results/paper-src/power_*.csv
    python3 scripts/plot_power.py           # power_efficiency/results/power_*.csv (written by the parsers)

(a) reads hbm_evolution/data/hbm_bandwidth.csv in both cases.
"""

import argparse
import glob
import os
import sys

import matplotlib
matplotlib.use('Agg')
import matplotlib.lines as mlines
import matplotlib.patches as mpatches
import matplotlib.pyplot as plt
import matplotlib.ticker as ticker
import pandas as pd

EXP_DIR = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.join(EXP_DIR, '..', '..', 'common', 'python'))
import plot_style as ps  # noqa: E402

C = ps.COLORS
GROUPS = {'NVIDIA GPU': (C['blue'], 'o'), 'AMD GPU': (C['orange'], 's'),
          'AMD/Xilinx FPGA': (C['green'], '^'), 'Intel/Altera FPGA': (C['purple'], 'D')}
DEVICES = {'L4': C['blue'], 'V80': C['green'], 'U55C': C['green'], 'MI210': C['orange'], 'H100': C['blue']}
BIDIRECTIONAL = ['simultaneous_wr_rd', 'dtod']
POWER_COLOR = '#CC0099'

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('--paper', action='store_true', help='plot the data behind the paper')
args = parser.parse_args()

results = os.path.join(EXP_DIR, 'power_efficiency', 'results', 'paper-src' if args.paper else '')
power = pd.concat(pd.read_csv(f) for f in sorted(glob.glob(os.path.join(results, 'power_*.csv'))))
power = power[power['mode'].isin(BIDIRECTIONAL)].set_index('device')
power = power.loc[sorted(power.index, key=list(DEVICES).index)]  # paper order; other labels are an error
evolution = pd.read_csv(os.path.join(EXP_DIR, 'hbm_evolution', 'data', 'hbm_bandwidth.csv'))

font = ps.FONT_COLUMN
ps.setup()
fig, (ax_a, ax_b) = plt.subplots(1, 2, figsize=(3.5, 3.0), gridspec_kw={'width_ratios': [1.15, 0.85]})
fig.subplots_adjust(left=0.15, right=0.98, top=0.84, bottom=0.30, wspace=0.58)

# (a) peak HBM bandwidth
for group, (color, marker) in GROUPS.items():
    rows = evolution[evolution['group'] == group]
    ax_a.plot(rows['year'], rows['peak_bw_GBps'], color=color, marker=marker, markersize=3.5,
              linewidth=1.3, label=group, zorder=4)
ax_a.set_xlim(2014.5, 2025.5)
ax_a.set_ylim(0, 9000)
ax_a.set_xticks([2015, 2018, 2021, 2024])
ax_a.set_yticks([0, 2000, 4000, 6000, 8000])
ax_a.yaxis.set_major_formatter(ticker.FuncFormatter(lambda y, _: f'{y / 1000:.0f}'))
ax_a.set_xlabel('Year', fontsize=font['label'])
ax_a.set_ylabel('Peak HBM bandwidth\n(×10³ GB/s)', fontsize=font['label'])
ps.style_axes(ax_a, font=font, grid_lw=0.7)
ax_a.grid(axis='x', linestyle=':', linewidth=0.7, color='black', zorder=0)

# (b) energy efficiency (bars) and power (line, right axis)
xs = range(len(power))
ax_b.bar(xs, power['efficiency_mean_GBpJ'], width=0.55, color=[DEVICES[d] for d in power.index],
         edgecolor='white', linewidth=0.3, zorder=3)
ax_b.set_xticks(xs)
ax_b.set_xticklabels(power.index, rotation=35, ha='right', rotation_mode='anchor')
ax_b.set_ylim(0, 11)
ax_b.set_ylabel('Energy efficiency (GB/J)', fontsize=font['label'], labelpad=2)
ps.style_axes(ax_b, font=font, grid_lw=0.7)
ax_p = ax_b.twinx()
ax_p.plot(xs, power['power_mean_W'], color=POWER_COLOR, marker='o', markersize=4, linewidth=1.4,
          linestyle='--', zorder=6, clip_on=False)
ax_p.set_ylim(0, 500)
ax_p.set_yticks([0, 100, 200, 300, 400])
ax_p.set_ylabel('Power (W)', fontsize=font['label'], color=POWER_COLOR, labelpad=3)
ax_p.tick_params(axis='y', labelsize=font['tick'], colors=POWER_COLOR, length=3)
ax_p.spines['right'].set_color(POWER_COLOR)
for side in ('top', 'left'):
    ax_p.spines[side].set_visible(False)
ax_b.legend(handles=[mpatches.Patch(facecolor='#aaaaaa', edgecolor='#555555', linewidth=0.7, label='Energy eff.'),
                     mlines.Line2D([], [], color=POWER_COLOR, marker='o', markersize=3.5, linewidth=1.4,
                                   linestyle='--', label='Power')],
            loc='upper left', bbox_to_anchor=(0.02, 1.04), fontsize=font['legend'], handlelength=1.3,
            handletextpad=0.3, borderpad=0.3, labelspacing=0.18, **ps.LEGEND)

for ax, label in [(ax_a, '(a)'), (ax_b, '(b)')]:
    ax.text(0.5, -0.30, label, transform=ax.transAxes, ha='center', va='top', fontsize=font['label'])
fig.legend(*ax_a.get_legend_handles_labels(), loc='upper center', bbox_to_anchor=(0.57, 0.96), ncol=4,
           fontsize=font['legend'], handlelength=1.2, handletextpad=0.30, columnspacing=0.55,
           borderpad=0.30, labelspacing=0.2, **ps.LEGEND)

for device, r in power.iterrows():
    print(f'{device}: {r["efficiency_mean_GBpJ"]:.3f} GB/J, {r["power_mean_W"]:.1f} W, {r["bw_mean_GBps"]:.1f} GB/s')
for path in ps.save(fig, os.path.join(EXP_DIR, 'figures', 'paper-src' if args.paper else ''), 'hbm_bw_efficiency'):
    print(path)
