# 4.3 Hardening common blocks (Fig. 6)

This directory contains the hardware designs and scripts for the crossbar study of Section 4.3, analyzing how the area and routing utilization of soft crossbars grows with the number of ports and data width. Like Section 3.4, there is no software and no hardware to run; instead, the results are presented in terms of the design's resources and routing utilization.

## Table of contents
[Experiment overview](#experiment-overview)

[Folder structure](#folder-structure)

[Hardware synthesis](#hardware-synthesis)

[Parsing the results](#parsing-the-results)

[Plotting](#plotting)

## Experiment overview
As a representative many-to-many pattern, we use the `Dictionary` module from [libstf](https://github.com/fpgasystems/libstf), a library of streaming operators for data processing on FPGAs. The dictionary processes 8 lanes (elements) per clock cycle and stores its values in N banks (ports). Requests are routed from the 8 lanes to the N banks through one crossbar, and the results are routed from the N banks back to the 8 lanes through a second crossbar. Therefore, the crossbars grow with the number of ports and with the value width, while the rest of the dictionary stays (almost) the same. The dictionary is wrapped in a Coyote vFPGA, which receives the values and the IDs from host memory (via `axi_host_recv`). The experiment sweep covers 24 points:

| Parameter | CMake parameter | Values |
|---|---|---|
| Value width (bits) | `VALUE_WIDTH` | 8, 16, 32, 64 |
| Ports (banks) | `NUM_PORTS` | 2, 4, 8, 16, 32, 64 |
| Lanes | `NUM_ELEMENTS` | 8 (fixed) |

For every point, Fig. 6 shows (a) the LUTs and (b) the registers of the two crossbars, as a percentage of the device, and (c) the global horizontal routing utilization of the whole design (as routed with Coyote, since routing utilization without a complete shell means little on itw own).

The design is built with the version of Coyote pinned by libstf (`libstf/coyote`), not with the Coyote submodule included in this artifact. Additionally, the experiments were done with Vivado 2024.2. Other versions of Vivado will also work, but may produce slightly different results.

## Folder structure
```
4.3_hardening/crossbar/
├── libstf/                 # git submodule, libstf at f7276f8 (with its own Coyote in libstf/coyote)
├── hw/
│   ├── CMakeLists.txt      # Coyote vFPGA with one libstf Dictionary
│   └── src/vfpga_top.svh.in
├── scripts/
│   ├── run_sweep.sh            # builds all (or some) points of the sweep, several at a time
│   ├── generate_reports.tcl    # utilization and timing reports of one routed build
│   ├── parse_reports.py        # builds -> results/dict_sweep_utilization.csv
│   └── plot_crossbar.py        # Fig. 6
├── results/paper-src/      # the data behind the paper
└── figures/paper-src/      # Fig. 6 of the paper
```

## Hardware synthesis
The builds require Vivado 2024.2 and libstf, including its Coyote. If the artifact was not cloned with `--recursive`, initialize the submodules from the root of the artifact:
```bash
git submodule update --init --recursive
```

In general, hardware builds take hours, so it's recommended to use `screen` or `tmux`, to make sure the build survives a lost connection. Every point is a separate build in `builds/w<VALUE_WIDTH>_n<NUM_PORTS>`. The parser script reads the value of the width and number of ports from the name of the build folder, so please keep the name as suggested. `generate_reports.tcl` writes the reports of the crossbars from the routed checkpoint. 

In the following, `<crossbar>` is the path to `4.3_hardening/crossbar`. For example, for 8-bit values and 2 ports:
```bash
source <path-to-vivado-2024.2>/settings64.sh

cd <crossbar>
mkdir -p builds/w8_n2
cmake -S hw -B builds/w8_n2 -DFDEV_NAME=u55c -DVALUE_WIDTH=8 -DNUM_PORTS=2
make -C builds/w8_n2 project
make -C builds/w8_n2 shell
vivado -mode batch -source scripts/generate_reports.tcl -tclargs builds/w8_n2
```
For the other points, only the folder name, `VALUE_WIDTH` and `NUM_PORTS` change.

Since running 24 builds by hand is tedious, `scripts/run_sweep.sh` automates them. For every point, it runs the four steps above in a clean build folder, `--jobs` builds at the same time, and writes all tool output to `builds/w<W>_n<N>/build.log`. By default, it builds all 24 points; `--points` takes a list of `<value width>:<ports>` pairs. From `<crossbar>`, with Vivado 2024.2 sourced:
```bash
bash scripts/run_sweep.sh --jobs 6                          # all 24 points, 6 at a time
bash scripts/run_sweep.sh --jobs 2 --points "8:2 64:64"     # 2 points
```
Each build needs about 12-20 GB of memory, so choose `--jobs` according to the RAM of the machine.

## Parsing the results
`scripts/parse_reports.py` goes through `builds/w<W>_n<N>` and writes `results/dict_sweep_utilization.csv`, in the same format as `results/paper-src/dict_sweep_utilization.csv` (same columns, order and number format), so the two can be compared directly, e.g., with `diff`. From `<crossbar>`:
```bash
python3 scripts/parse_reports.py
```
The columns are:

| Column | Description | Source (in the build folder) |
|---|---|---|
| `value_width`, `num_ports` | Point of the sweep | folder name |
| `luts`, `registers`, `bram_tiles`, `uram` | vFPGA after synthesis | `reports/config_0/user_synthed_c0_0.rpt` |
| `congestion_level` | Highest congestion level reported by `route_design` (0 if none) | `build.log` |
| `wns_ns` | WNS of the design | `reports/shell_timing_summary.rpt` |
| `routing_vert_pct`, `routing_horiz_pct` | Global vertical and horizontal routing utilization of the design | `build.log` |
| `impl_luts`, `impl_registers` | vFPGA after implementation | `reports/utilization_hier.rpt` |
| `xbar_luts`, `xbar_registers` | Both crossbars after implementation | `reports/utilization_hier.rpt` |
| `*_pct` | The counts above as a percentage of the device's CLB LUTs or registers | `reports/shell_utilization.rpt` |
| `route_delay_pct` | Routing share of the data path delay of the worst vFPGA path | `reports/timing_user.rpt` |

## Plotting
To plot Fig. 6, from `<crossbar>` (the required Python packages are listed in `requirements.txt` at the root of the artifact):
```bash
python3 scripts/plot_crossbar.py            # results/ -> figures/crossbar_scaling.{pdf,png}
python3 scripts/plot_crossbar.py --paper    # results/paper-src/ -> figures/paper-src/crossbar_scaling.{pdf,png}
```
The three panels are `xbar_luts_pct`, `xbar_registers_pct` and `routing_horiz_pct` over the number of ports, one line per value width.
