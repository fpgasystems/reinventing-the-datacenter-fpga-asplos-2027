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

"""Shared plot conventions for all Section-3 figures.

Usage (the script chooses the backend, e.g. matplotlib.use('Agg') for file output):
    import plot_style as ps
    ps.setup()
    fig, ax = plt.subplots(...)
    ...
    ps.style_axes(ax)
    ps.save(fig, '<experiment>/figures', 'name')
"""

import os

import matplotlib

# Colours: blue, orange, green, purple (assigned per figure, not per device).
COLORS = {'blue': '#4878d0', 'orange': '#ee854a', 'green': '#009e72', 'purple': '#956cb4'}
PALETTE = list(COLORS.values())
# Lighter tints of blue/orange, used as the second shade of a pair (e.g. uncompressed).
LIGHT = {'blue': '#87b0e0', 'orange': '#f5b88a'}

# Hatches: compressed bitstreams are solid, uncompressed ones are hatched.
HATCH = {'compressed': '', 'uncompressed': '//'}

# Font sizes (axis labels, tick labels, legend). FONT_COLUMN is for the
# single-column paper figures (Fig. 1, 3, 4), which are drawn at 3.5 in;
# Fig. 3 overrides the legend size with 7.5.
FONT = {'label': 14, 'tick': 13, 'legend': 11}
FONT_COLUMN = {'label': 10, 'tick': 9, 'legend': 9}

EDGE = '#999999'
LABEL_BOX = {'boxstyle': 'square,pad=0.3', 'facecolor': 'white', 'edgecolor': EDGE}
LABEL_POS = {'left': (0.04, 0.975), 'right': (0.96, 0.975)}
LEGEND = {'frameon': True, 'framealpha': 1.0, 'edgecolor': EDGE, 'fancybox': False}

PNG_DPI = 200


def setup():
    """Global rcParams: embed TrueType fonts (Type 42) in PDF/PS."""
    matplotlib.rcParams['pdf.fonttype'] = 42
    matplotlib.rcParams['ps.fonttype'] = 42


def style_axes(ax, hide=('top', 'right'), grid=True, grid_lw=0.8, font=FONT, tick_axis='both'):
    """Dotted black y-grid behind the data, hidden spines, tick label size."""
    if grid:
        ax.grid(axis='y', linestyle=':', linewidth=grid_lw, color='black', zorder=0)
    for side in hide:
        ax.spines[side].set_visible(False)
    ax.tick_params(axis=tick_axis, labelsize=font['tick'])


def label_box(ax, text, side='left', font=FONT):
    """Boxed panel label in axes coordinates (left, or right when bars occupy the left)."""
    x, y = LABEL_POS[side]
    return ax.text(x, y, text, transform=ax.transAxes, va='top',
                   ha='left' if side == 'left' else 'right',
                   fontsize=font['legend'], bbox=LABEL_BOX)


def save(fig, fig_dir, name):
    """Write <fig_dir>/pdf/<name>.pdf and <fig_dir>/png/<name>.png."""
    paths = []
    for ext in ('pdf', 'png'):
        out_dir = os.path.join(fig_dir, ext)
        os.makedirs(out_dir, exist_ok=True)
        path = os.path.join(out_dir, f'{name}.{ext}')
        fig.savefig(path, bbox_inches='tight', dpi=PNG_DPI if ext == 'png' else None)
        paths.append(path)
    return paths
