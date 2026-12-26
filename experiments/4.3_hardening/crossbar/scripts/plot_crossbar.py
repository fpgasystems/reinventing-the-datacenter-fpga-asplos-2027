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

"""Fig. 6: crossbar LUTs, crossbar registers and horizontal routing utilization over the number of
dictionary ports, one line per value width.

    python3 scripts/plot_crossbar.py --paper  # results/paper-src/ -> figures/paper-src/crossbar_scaling.{pdf,png}
    python3 scripts/plot_crossbar.py          # results/ (parse_reports.py) -> figures/crossbar_scaling.{pdf,png}
"""

import argparse
import os
import sys

import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
import pandas as pd

EXP_DIR = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.join(EXP_DIR, '..', '..', '..', 'common', 'python'))
import plot_style as ps  # noqa: E402

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('--paper', action='store_true', help='plot the data behind the paper')
args = parser.parse_args()

df = pd.read_csv(os.path.join(EXP_DIR, 'results', 'paper-src' if args.paper else '', 'dict_sweep_utilization.csv'))

panels = [
    ('xbar_luts_pct', 'LUTs [%]'),
    ('xbar_registers_pct', 'Registers [%]'),
    ('routing_horiz_pct', 'Routing util. [%]'),
]
markers = ['o', 's', '^', 'D']
font = ps.FONT_COLUMN

ps.setup()
fig, axes = plt.subplots(1, 3, figsize=(7.0, 2.0))
for ax, (column, ylabel) in zip(axes, panels):
    for i, width in enumerate(sorted(df['value_width'].unique())):
        rows = df[df['value_width'] == width].sort_values('num_ports')
        ax.plot(rows['num_ports'], rows[column], color=ps.PALETTE[i], marker=markers[i],
                markersize=4, label=f'{width}-bit values', zorder=3)
    ax.set_xscale('log', base=2)
    ax.set_xticks([2, 4, 8, 16, 32, 64])
    ax.set_xticklabels(['2', '4', '8', '16', '32', '64'])
    ax.set_xlabel('#Ports', fontsize=font['label'])
    ax.set_ylabel(ylabel, fontsize=font['label'])
    ax.set_ylim(bottom=0)
    ps.style_axes(ax, font=font)

handles, labels = axes[0].get_legend_handles_labels()
fig.legend(handles, labels, loc='lower center', bbox_to_anchor=(0.5, 1.0), ncol=4,
           fontsize=font['legend'], **ps.LEGEND)
fig.tight_layout()
for path in ps.save(fig, os.path.join(EXP_DIR, 'figures', 'paper-src' if args.paper else ''), 'crossbar_scaling'):
    print(path)
