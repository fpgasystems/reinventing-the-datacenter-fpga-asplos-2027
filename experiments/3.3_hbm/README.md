# 3.3 HBM performance (Fig. 2b, Fig. 3, Table 1, Fig. 4)

This directory contains the hardware, software and plotting scripts for the HBM experiments of Section 3.3 of the paper. All hardware designs target the V80. Each figure and table has its own section below, with the commands to build, run and plot it. The driver and the deployment are the same for all of them, so they are described once, in [Common steps](#common-steps). Fig. 4 doesn't use Coyote and has its own README in `power_efficiency/`.

## Table of contents
[Experiment overview](#experiment-overview)

[Folder structure](#folder-structure)

[Common steps](#common-steps)

[Fig. 3a: throughput vs. number of NMUs](#fig-3a-throughput-vs-number-of-nmus)

[Fig. 2b: routing congestion](#fig-2b-routing-congestion)

[Fig. 3b: request size and stride](#fig-3b-request-size-and-stride)

[Table 1: concurrent reads and writes](#table-1-concurrent-reads-and-writes)

[Fig. 4: energy efficiency](#fig-4-energy-efficiency)

[Additional information](#additional-information)

## Experiment overview
The V80 reaches its HBM through the NoC, via 64 NoC master units (NMUs), two per pseudo-channel. The experiments look at how well a user design can actually use this bandwidth:

| Folder | What it measures | Paper item |
|---|---|---|
| `chan_scaling` | Read throughput when 1 to 28 NMUs are driven at the same time (4 vFPGAs with 7 card streams each), and the resource utilization of this design | Fig. 3a, utilization in Section 3.3 |
| `congestion_map` | Routing congestion of the 28-NMU design | Fig. 2b |
| `addr_map_stride` | Read throughput of one NMU as a function of the request size and the stride between requests, for two HBM address maps (A and B) | Fig. 3b |
| `rdwr` | Read, write and concurrent read + write throughput of one NMU, same and different pseudo-channels, with and without striping | Table 1 |
| `power_efficiency`, `hbm_evolution` | HBM bandwidth per Joule on U55C, V80 and GPUs, and the peak HBM bandwidth of GPUs and FPGAs over time | Fig. 4b, Fig. 4a |

## Folder structure
```
3.3_hbm/
├── chan_scaling/       # hw/, sw/, results/    -> Fig. 3a
├── addr_map_stride/    # hw/, sw/, results/    -> Fig. 3b
├── rdwr/               # Table 1
│   ├── hw/{rd_wr,loopback}/
│   ├── sw/{rd_wr,loopback}/
│   └── results/
├── congestion_map/     # scripts/congestion_map.tcl -> Fig. 2b
├── power_efficiency/   # xbtest/, gpu/, results/   -> Fig. 4b (own README)
├── hbm_evolution/      # data/hbm_bandwidth.csv    -> Fig. 4a
├── scripts/            # plot_hbm.py (Fig. 3), plot_power.py (Fig. 4)
└── figures/            # Plots of new runs; figures/paper-src/ for the paper data
```
Every part with a benchmark has a `results/` folder for new runs and `results/paper-src/` with the data behind the paper, as is.

## Common steps
### Hardware synthesis
All builds follow Coyote's default CMake flow and require Vivado. The paper experiments were done with Vivado 2025.2, though any version between 2024.2 and 2026.1 should work for the V80. Note, however, that different versions may lead to different timing closure. In general, hardware builds take hours, so it's recommended to use `screen` or `tmux`, to make sure the build survives a lost connection. Each part of the benchmark has its own build, listed in the section of the part, where `<3.3_hbm>` is the path to this folder. Before building, source Vivado:
```bash
source <path-to-vivado>/settings64.sh
```
Once complete, the image can be found in `<build folder>/bitstreams/cyt_top.pdi`; the V80 is a Versal device, so a programmable device image is generated instead of a bitstream.

### Software and driver compilation
The software of each part is in its `sw` folder, listed in the section of the part. From that folder:
```bash
mkdir build_sw && cd build_sw
cmake ../
make
```
The binary is always `build_sw/test`.

**N.B.** The software must be compiled on the node running the experiments. A common error is to compile the software on a build server and run it on a deployment server with an FPGA. This can, however, lead to the software crashing if the CPU or the OS differs between the two (due to illegal instruction exceptions).

The V80 is a Versal device, hence, from the root of the artifact:
```bash
make -C coyote/driver TARGET_PLATFORM=versal
```
The driver module is `coyote/driver/build/coyote_driver.ko`.

### Deploying on the ETHZ HACC
Unless otherwise noted, the experiments in the paper were conducted on the [AMD-ETHZ Heterogeneous Accelerated Compute Cluster (HACC)](https://systems.ethz.ch/research/data-processing-on-modern-hardware/hacc.html), which hosts nodes with varying FPGAs, including U55C, V80 and VCK5000. The HACC is generally publicly available to researchers who can apply for access through the [AMD University Program on HACCs](https://www.amd-haccs.io/). Resources on how to access the ETH HACC cluster, book nodes and configure experiments can be found in the ETH HACC [documentation](https://github.com/fpgasystems/hacc).

At the time of artifact preparation (December 2026), the experiments described in Section 3.3 can be conducted on the following nodes:
- V80: hacc-gpu-v80-(01|02)

The systems above are configured with Ubuntu 22.04 running Linux 6.8.0 and hugepages enabled; though the configuration of nodes is subject to change over time. Additionally, all nodes include Vivado, CMake and gcc.

Coyote already includes a helper script, `coyote/util/program_hacc_local.sh`, which programs the FPGA with a bitstream and inserts the driver:
```bash
bash coyote/util/program_hacc_local.sh <path-to-bitstream> <path-to-driver-ko> [<device>]
```
`<path-to-bitstream>` is the `cyt_top.pdi` of the part's design. `<device>` is the hdev device number of the FPGA (default: 1). A successful completion of the FPGA programming and driver insertion can be checked via a call to
```bash
sudo dmesg
```

If the driver insertion and bitstream programming went correctly through, the last printed message should be `probe returning 0`. If you see this, your system is all ready to run the part, as described in its section.

### Deploying on an independent set-up
Before deploying the experiment on an independent set-up, ensure the following system requirements are met:
- **FPGA**: AMD Alveo V80, also connected via JTAG to program the FPGA
- **Linux >= 5**; experiments conducted in the paper used **Linux 6.8 on Ubuntu 22.04 LTS**
- **CMake >= 3.16** and a C++ compiler (e.g., gcc, clang) supporting the **C++17 standard**
- **Vivado**, to build the hardware (described above) and program the FPGA via the Hardware Manager
- **Hugepages enabled**

The steps to follow when deploying the experiment on an independent set-up are:

0. Remove any stock FPGA drivers from AMI/XRT: `sudo rmmod ami` (V80 with AMI) or `sudo rmmod xocl` and `sudo rmmod xclmgmt` (U55C/VCK5000 with XRT). If the FPGA is already running Coyote, remove its driver: `sudo rmmod coyote_driver`.
1. Program the FPGA with the synthesized bitstream, using the Vivado Hardware Manager via the GUI or a custom script. The image is `<build folder>/bitstreams/cyt_top.pdi`. An example TCL script to program the bitstream can be found [here](https://github.com/fpgasystems/hdev/blob/main/cli/program/flash_bitstream.tcl).
2. Rescan the PCIe devices (e.g., by removing the FPGA's PCIe device and rescanning the bus via `/sys/bus/pci`); this may require some tuning for your system. Alternatively, you can do a **warm** reboot of the system, which rescans PCIe but keeps the bitstream loaded.
3. Insert the driver using `sudo insmod coyote/driver/build/coyote_driver.ko`.

If the driver insertion and bitstream programming went correctly through, the last printed message in `sudo dmesg` should be `probe returning 0`. If you see this, your system is all ready to run the experiment.

### Plotting
The benchmarks write the CSVs directly; no parsing is needed. All CSVs end in `n_runs, throughput_mean_GiBps, throughput_std_GiBps`, mean and standard deviation over the runs. The required Python packages are listed in `requirements.txt` at the root of the artifact. Fig. 3 (both panels) is plotted with one script, from this folder:
```bash
python3 scripts/plot_hbm.py            # chan_scaling/results/hbm_scaling.csv, addr_map_stride/results/stride_*.csv -> figures/hbm_fig3.{pdf,png}
python3 scripts/plot_hbm.py --paper    # the */results/paper-src/ data -> figures/paper-src/hbm_fig3.{pdf,png}
```

## Fig. 3a: throughput vs. number of NMUs
**Hardware:**
```bash
cd <3.3_hbm>/chan_scaling/hw
mkdir build_hw && cd build_hw
cmake ../
make project && make bitgen
```

**Software:** `chan_scaling/sw`, see [Software and driver compilation](#software-and-driver-compilation).

**Running:** with the `chan_scaling` image loaded, from `chan_scaling/sw/build_sw`:
```bash
./test --out <3.3_hbm>/chan_scaling/results                    # 1 to 28 channels
```
The options are `--size` / `-s` (default 32 MiB): transfer size per channel in bytes; `--runs` / `-r` (default 50); `--out` (default `.`).

**Results:** `chan_scaling/results/hbm_scaling.csv`, one row per number of channels (`n_regions, n_card_axi, n_channels, size_B, ...`). Fig. 3a is plotted together with Fig. 3b, see [Plotting](#plotting).

## Fig. 2b: routing congestion
Fig. 2b is a screenshot of the routed 28-NMU design of [Fig. 3a](#fig-3a-throughput-vs-number-of-nmus) in the Vivado GUI, so it needs no build of its own. With the `chan_scaling` build done:
```bash
vivado -mode gui -source congestion_map/scripts/congestion_map.tcl -tclargs <routed shell checkpoint>
```
where the checkpoint is the routed shell in `chan_scaling/hw/build_hw/checkpoints/shell_routed.dcp`.

This opens the routed checkpoint and highlights the HBM block design of the shell (`inst_shell/inst_int_hbm`) in green. For the congestion view, select in the Device window: Metric => "Vertical and Horizontal Routing Congestion per CLB". The script also writes `congestion.rpt` in the current folder.

## Fig. 3b: request size and stride

**Hardware:** one build per address map.
```bash
# Map A: Coyote's default block address map
cd <3.3_hbm>/addr_map_stride/hw
mkdir build_hw_map_a && cd build_hw_map_a
cmake ../ -DHBM_ADDR_MAP=coyote_block
make project && make bitgen

# Map B: Vivado's ROW_BANK_COLUMN_BGO address map
cd <3.3_hbm>/addr_map_stride/hw
mkdir build_hw_map_b && cd build_hw_map_b
cmake ../ -DHBM_ADDR_MAP=row_bank_column_bgo
make project && make bitgen
```

**Software:** `addr_map_stride/sw`, see [Software and driver compilation](#software-and-driver-compilation).

**Running:** from `addr_map_stride/sw/build_sw`, with the image of the matching address map loaded:
```bash
./test --map coyote_block --out <3.3_hbm>/addr_map_stride/results           # Map A image
./test --map row_bank_column_bgo --out <3.3_hbm>/addr_map_stride/results    # Map B image
```
The options are `--map` (required, `coyote_block` or `row_bank_column_bgo`, has to match the bitstream; also labels the CSV); `--runs` / `-r` (default 50); `--warmups` / `-w` (default 10); `--buf-size-mib` / `-b` (default 128); `--out`. The sweep is fixed in the code: request sizes of 256 B to 2 KiB, strides from sequential to 128 KiB.

**Results:** `addr_map_stride/results/stride_<map>.csv`, one row per (request size, stride) (`hbm_addr_map, req_size_B, stride_label, stride_B, n_reps, total_B, ...`). Fig. 3b is plotted together with Fig. 3a, see [Plotting](#plotting).

## Table 1: concurrent reads and writes

**Hardware:** three builds.
```bash
# RD and WR (rdwr/hw/rd_wr)
cd <3.3_hbm>/rdwr/hw/rd_wr
mkdir build_hw && cd build_hw
cmake ../ -DFDEV_NAME=v80
make project && make bitgen

# RD+WR on the same and on distinct pseudo-channels, no striping (rdwr/hw/loopback)
cd <3.3_hbm>/rdwr/hw/loopback
mkdir build_hw_no_stripe && cd build_hw_no_stripe
cmake ../ -DFDEV_NAME=v80 -DEN_MEM_STRIPE=0
make project && make bitgen

# RD+WR with striping (rdwr/hw/loopback)
cd <3.3_hbm>/rdwr/hw/loopback
mkdir build_hw_stripe && cd build_hw_stripe
cmake ../ -DFDEV_NAME=v80 -DEN_MEM_STRIPE=1
make project && make bitgen
```

**Software:** `rdwr/sw/rd_wr` and `rdwr/sw/loopback`, see [Software and driver compilation](#software-and-driver-compilation).

**Running:**
```bash
# From rdwr/sw/rd_wr/build_sw, with the rd_wr image loaded
./test --operation 0 --out <3.3_hbm>/rdwr/results              # reads
./test --operation 1 --out <3.3_hbm>/rdwr/results              # writes

# From rdwr/sw/loopback/build_sw, with the EN_MEM_STRIPE=0 image loaded
./test --mode rdwr --out <3.3_hbm>/rdwr/results                # same pseudo-channel
./test --mode rdwr_distinct_pc --out <3.3_hbm>/rdwr/results    # different pseudo-channels

# From rdwr/sw/loopback/build_sw, with the EN_MEM_STRIPE=1 image loaded
./test --mode rdwr_stripe --out <3.3_hbm>/rdwr/results         # striping
```
The options are:
- `rdwr/sw/rd_wr`: `--operation` / `-o` (0 read, 1 write; default 0); `--runs` / `-r` (default 50); `--min_size` / `-x` (default 64 B); `--max_size` / `-X` (default 4 MiB); `--out`.
- `rdwr/sw/loopback`: `--mode` / `-m` (required: `rdwr`, `rdwr_distinct_pc` or `rdwr_stripe`, has to match the bitstream); `--runs` / `-r` (default 50); `--out`. Transfers are 32 MiB.

For `rdwr_distinct_pc`, the source and destination buffers are placed in different pseudo-channels; in `rdwr`, both are in the same one.

**Results:** `rdwr/results/hbm_rd.csv`, `hbm_wr.csv`, `hbm_rdwr.csv`, `hbm_rdwr_distinct_pc.csv`, `hbm_rdwr_stripe.csv`. `hbm_rd.csv` and `hbm_wr.csv` have one row per transfer size, the others a single row for the 32 MiB transfer (`board, hbm_impl, clock_MHz, mode, size_B, n_reps, ...`).

<!-- TODO: Table 1 has no script. The values are the throughput_mean_GiBps columns of the rdwr CSVs: RD (hbm_rd.csv) and WR (hbm_wr.csv) at the transfer size of the paper, RD+WR at 32 MiB. Decide how Table 1 is regenerated. -->

## Fig. 4: energy efficiency
Fig. 4 uses vendor tools (xbtest, CUDA, ROCm) instead of Coyote; see [`power_efficiency/README.md`](power_efficiency/README.md). It is plotted with `scripts/plot_power.py`.

