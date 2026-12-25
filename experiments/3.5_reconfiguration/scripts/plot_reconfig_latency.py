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

"""Fig. 5: DFX reconfiguration latency (bars, left axis) and latency normalised to its theoretical minimum (lines, right axis).

    python3 scripts/plot_reconfig_latency.py --paper   # results/paper-src/{dfx_latency_results,sizes}.csv
    python3 scripts/plot_reconfig_latency.py           # results/dfx_*.csv (run_reconfig_bench.py), results/sizes.csv (extract_sizes.py)

Bars: mean over the three apps of each app's mean latency; error bars: standard deviation over the apps.
Lines: latency / theoretical minimum, averaged over the apps. The minimum is an image size divided by the configuration
bandwidth (AMD UG909): U55C, the loaded image (compressed or not) at 800 MB/s (ICAP); V80, the uncompressed image at
3.2 GB/s for compressed images and 6.4 GB/s for uncompressed ones (Versal counts the bandwidth on uncompressed data).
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
import numpy as np
import pandas as pd
from matplotlib.legend_handler import HandlerTuple

EXP_DIR = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.join(EXP_DIR, '..', '..', 'common', 'python'))
import plot_style as ps  # noqa: E402
import units  # noqa: E402

KEYS = ['device', 'lut_k', 'app', 'compressed']
# Configuration bandwidth (B/s) by (device, compressed)
RATE = {('u55c', True): 800 * units.RATE['MBps'], ('u55c', False): 800 * units.RATE['MBps'],
        ('v80', True): 3.2 * units.RATE['GBps'], ('v80', False): 6.4 * units.RATE['GBps']}
# (device, compressed, colour, marker, linestyle, marker edge width, label)
CASES = [
    ('u55c', True, ps.COLORS['blue'], 'o', '-', 0.0, 'U55C compressed'),
    ('u55c', False, ps.LIGHT['blue'], 's', '--', 0.0, 'U55C uncompressed'),
    ('v80', True, ps.COLORS['orange'], '^', '-', 0.0, 'V80 compressed'),
    ('v80', False, ps.LIGHT['orange'], 'x', '--', 1.8, 'V80 uncompressed'),
]
LUT_KS = [200, 400, 600, 800]
BAR_WIDTH = 0.18
BAR_OFFSETS = [-0.27, -0.09, 0.09, 0.27]
X = np.arange(len(LUT_KS))

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('--paper', action='store_true', help='plot the data behind the paper')
args = parser.parse_args()

src = os.path.join(EXP_DIR, 'results', 'paper-src' if args.paper else '')
sizes = pd.read_csv(os.path.join(src, 'sizes.csv')).set_index(KEYS)['size_B']
if args.paper:
    # One row per (device, lut_k, app, compressed): mean of 5 runs of the driver's time, in whole ms
    lat = pd.read_csv(os.path.join(src, 'dfx_latency_results.csv')).rename(columns={'kernel_avg_ms': 'latency_ms'})
    name = 'reconfiguration_latency'
else:
    lat = pd.concat(pd.read_csv(f) for f in sorted(glob.glob(os.path.join(src, 'dfx_*.csv'))))
    lat['latency_ms'] = units.convert(lat['latency_us'], 'us', 'ms')
    name = 'reconfiguration_latency'

per_app = lat.groupby(KEYS)['latency_ms'].mean().reset_index()
# Theoretical minimum (s): U55C, the loaded image; V80, the uncompressed image
min_s = [sizes[(d, k, a, c if d == 'u55c' else False)] / RATE[(d, c)] for d, k, a, c in per_app[KEYS].itertuples(index=False)]
per_app['norm'] = per_app['latency_ms'] / units.convert(np.array(min_s), 's', 'ms')
stats = per_app.groupby(['device', 'compressed', 'lut_k']).agg(
    latency_ms=('latency_ms', 'mean'), std_ms=('latency_ms', 'std'), norm=('norm', 'mean'))
print(stats.round(3).to_string())

ps.setup()
fig, ax_lat = plt.subplots(figsize=(6, 3.8))
fig.subplots_adjust(left=0.13, right=0.84, top=0.80, bottom=0.12)
ax_norm = ax_lat.twinx()

handles = []
for i, (device, compressed, color, marker, ls, mew, label) in enumerate(CASES):
    s = stats.loc[(device, compressed)].reindex(LUT_KS)
    ax_lat.bar(X + BAR_OFFSETS[i], s['latency_ms'], BAR_WIDTH, color=color, edgecolor='none', alpha=0.7, zorder=3,
               yerr=s['std_ms'], error_kw=dict(elinewidth=0.7, capsize=1.5, ecolor='black'))
    ax_norm.plot(X, s['norm'], color=color, linestyle=ls, marker=marker, markersize=7, linewidth=2.0,
                 markeredgewidth=mew, zorder=5)
    handles.append((mpatches.Patch(facecolor=color, edgecolor='none', alpha=0.7),
                    mlines.Line2D([], [], color=color, linestyle=ls, marker=marker, markersize=7, linewidth=2.0,
                                  markeredgewidth=mew)))

ax_lat.set_xticks(X)
ax_lat.set_xticklabels([str(k) for k in LUT_KS])
ax_lat.set_xlabel('kLUTs', fontsize=ps.FONT['label'])
ax_lat.set_ylabel('Reconfiguration latency [ms]', fontsize=ps.FONT['label'])
ax_lat.set_xlim(X[0] - 0.5, X[-1] + 0.5)
ax_lat.set_ylim(0, 110)
ps.style_axes(ax_lat, hide=('top',))
ax_norm.set_ylabel('Normalized latency\n(achieved / theoretical)', fontsize=ps.FONT['label'])
ax_norm.set_ylim(-0.3, 2.4)
ps.style_axes(ax_norm, hide=('top',), grid=False, tick_axis='y')

fig.legend(handles=handles, labels=[c[-1] for c in CASES], handler_map={tuple: HandlerTuple(ndivide=None, pad=0.5)},
           loc='lower center', bbox_to_anchor=(0.5, 0.80), ncol=2, fontsize=ps.FONT['legend'], **ps.LEGEND,
           handlelength=3.5, handletextpad=0.35, borderpad=0.35, labelspacing=0.2, columnspacing=0.8)
ax_lat.legend(handles=[mpatches.Patch(facecolor='#666666', edgecolor='none', alpha=0.7),
                       mlines.Line2D([], [], color='#666666', linestyle='-', marker='o', markersize=7, linewidth=2.0)],
              labels=['bar: latency [ms]', 'line: norm. latency'], loc='upper left', bbox_to_anchor=(0.01, 0.99),
              ncol=1, fontsize=ps.FONT['legend'], **ps.LEGEND, handlelength=1.6, handletextpad=0.35, borderpad=0.35,
              labelspacing=0.2)

for path in ps.save(fig, os.path.join(EXP_DIR, 'figures', 'paper-src' if args.paper else ''), name):
    print(f'Saved {path}')
