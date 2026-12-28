# 4.1 Arm cores (Tables 5, 6, 7)

This directory contains the hardware design, the benchmarks and the scripts for the Arm core experiments of Section 4.1 of the paper. We measure the memory bandwidth and latency of the two Cortex-A72 cores of the VCK5000 and their run time on a set of typical kernels, and compare them with the eight Cortex-A72 cores of an NVIDIA BlueField-2 DPU. Following the layout of the other experiments, `hw` contains the hardware design, `arm` contains the benchmarks that run on the Arm cores, and `scripts` runs the benchmarks and parses the results.

## Table of contents
[Experiment overview](#experiment-overview)

[Folder structure](#folder-structure)

[Hardware synthesis](#hardware-synthesis)

[Software and driver compilation](#software-and-driver-compilation)

[Deploying and running the benchmark](#deploying-and-running-the-benchmark)

[Running on the BlueField-2](#running-on-the-bluefield-2)

[Parsing the results](#parsing-the-results)

[Additional information](#additional-information)

## Experiment overview
Coyote can build a Linux image for the Arm cores of Versal devices and include it in the device image, so that Linux boots every time the card is programmed. In this experiment, the root file system of this Linux image also contains three widely used memory benchmarks, which are compiled for the Cortex-A72 during the hardware build. After programming the card, a script logs in on the console of the Arm cores and runs the benchmarks:

| Benchmark | Command | What it measures | Paper item |
|---|---|---|---|
| [tinymembench](https://github.com/ssvb/tinymembench) | `tinymembench` | Copy (`standard memcpy`) and fill (`standard memset`) bandwidth, and the latency of a single random read in a 64 MiB buffer; one thread | Table 5 |
| [multichase](https://github.com/google/multichase) | `multichase -m 512M -v` | Pointer-chase latency in 512 MiB, one thread, 5 samples | Table 6 |
| multiload (part of multichase) | `multiload -n 5 -t 2 -m 512M -l memcpy-libc -v`, the same with `memset-libc` | Sustained copy and fill bandwidth in 512 MiB with both cores, 5 samples | Table 6 |
| [meabo](https://github.com/ARM-software/meabo) | `meabo -C 2` | Run time of ten phases of typical kernels (vector arithmetic, sparse matrix-vector product, linked lists, random accesses, ...) with both cores, default sizes | Table 7 |

The BlueField-2 column of the tables comes from runs of the same benchmarks on the DPU's eight cores (`-t 8` and `-C 8`), built natively with Ubuntu 22.04 and GCC 11.4 (see [Running on the BlueField-2](#running-on-the-bluefield-2)). The results of both devices are included in `results/paper-src/`.

The hardware is built in Coyote's static flow for the VCK5000, as Coyote's Example 15 (Arm cores), with the following parameters, all set in `hw/CMakeLists.txt`:

| Parameter | Value | Meaning |
|---|---|---|
| `EN_ARM` | 1 | Arm cores interface, with a 4 KiB control window and an interrupt line for vFPGA 0 |
| `BUILD_LINUX` | 1 | Linux for the Arm cores, built with PetaLinux and included in `cyt_top.pdi` |
| `ARM_APP_DIR` | `arm/` | The benchmarks, installed in `/usr/bin` of the root file system |
| `N_REGIONS`, `N_CARD_AXI` | 1, 1 | One vFPGA with one card stream |

`EN_ARM` needs at least one vFPGA with a control window, so the design includes the latency vFPGA of Example 15 (`coyote/examples/15_arm_cores/hw/src/latency`). The benchmarks do not use it. Linux on the Arm cores uses the 4 GiB of the first of the VCK5000's four DDR4 controllers; the clocks are Coyote's defaults (250 MHz).

## Folder structure
```
4.1_arm/
├── hw/CMakeLists.txt           # VCK5000, EN_ARM, BUILD_LINUX, vFPGA of Coyote's Example 15
├── arm/
│   ├── fetch_benchmarks.sh     # clones tinymembench, multichase and meabo into arm/src/
│   ├── CMakeLists.txt          # ARM_APP_DIR project: builds the benchmarks into /usr/bin of Linux
│   └── build.sh                # compiles the benchmarks with their own Makefiles
├── scripts/
│   ├── run_arm.py              # runs the benchmarks over the console of the Arm cores
│   ├── run_bf2.sh              # builds and runs the benchmarks natively on a BlueField-2
│   ├── arm_jtag_console.tcl    # console of the Arm cores over JTAG (xsdb)
│   └── parse_arm.py            # logs -> CSVs -> Tables 5, 6 and 7
└── results/                    # Logs and CSVs of new runs
    └── paper-src/              # The data behind the paper
```

## Hardware synthesis
The build requires Vivado and PetaLinux of the same release; the paper experiments were done with Vivado and PetaLinux 2025.2. PetaLinux has its own host requirements, e.g., `/bin/sh` must be `bash` and a few packages must be installed (see the PetaLinux documentation, UG1144). The Linux build downloads packages from AMD's mirrors, so the build machine needs internet access. In general, hardware builds take hours, so it's recommended to use `screen` or `tmux`, to make sure the build survives a lost connection.

First, the benchmarks are cloned into `arm/src/`, at the commits used in the paper (requires internet access). Then, the hardware is built as usual, where `<4.1_arm>` is the path to this folder:
```bash
bash <4.1_arm>/arm/fetch_benchmarks.sh

source <path-to-vivado>/settings64.sh
source <path-to-petalinux>/settings.sh
cd <4.1_arm>/hw
mkdir build_hw && cd build_hw
cmake ../ -DFDEV_NAME=vck5000
make project && make bitgen
```
`make bitgen` ends by building Linux with the benchmarks and adding it to the device image, `build_hw/bitstreams/cyt_top.pdi`. After a change in `arm/`, `make linux` rebuilds only Linux and the device image, not the hardware.

## Software and driver compilation
There is no host software for this experiment, since the benchmarks run on the Arm cores. Programming the card on the HACC (see below) also inserts the Coyote driver, which is built from the root of the artifact with:
```bash
make -C coyote/driver TARGET_PLATFORM=versal
```
The module is in `coyote/driver/build/coyote_driver.ko`.

## Deploying and running the benchmark
### Deploying on the ETHZ HACC
Unless otherwise noted, the experiments in the paper were conducted on the [AMD-ETHZ Heterogeneous Accelerated Compute Cluster (HACC)](https://systems.ethz.ch/research/data-processing-on-modern-hardware/hacc.html), which hosts nodes with varying FPGAs, including U55C, V80 and VCK5000. The HACC is generally publicly available to researchers who can apply for access through the [AMD University Program on HACCs](https://www.amd-haccs.io/). Resources on how to access the ETH HACC cluster, book nodes and configure experiments can be found in the ETH HACC [documentation](https://github.com/fpgasystems/hacc).

At the time of artifact preparation (December 2026), the experiments described in Section 4.1 can be conducted on the following node:
- VCK5000: hacc-gpu-u55c-01

The systems above are configured with Ubuntu 22.04 running Linux 6.8.0; though the configuration of nodes is subject to change over time. Additionally, all nodes include Vivado, CMake and gcc.

Coyote already includes a helper script, `coyote/util/program_hacc_local.sh`, which programs the FPGA with a bitstream and inserts the driver:
```bash
bash coyote/util/program_hacc_local.sh <4.1_arm>/hw/build_hw/bitstreams/cyt_top.pdi coyote/driver/build/coyote_driver.ko <device>
```
`<device>` is the hdev device number of the VCK5000, which `hdev examine` lists. Linux starts booting on the Arm cores as soon as the card is programmed.

### Deploying on an independent set-up
Before deploying the experiment on an independent set-up, ensure the following system requirements are met:
- **FPGA**: AMD VCK5000, also connected via JTAG to program the FPGA and to reach the console of the Arm cores
- **Vivado**, to program the FPGA via the Hardware Manager, and its `xsdb` for the console
- **Python >= 3.10**; the parser also needs pandas (see `requirements.txt` at the root of the artifact)

The steps to follow when deploying the experiment on an independent set-up are:

0. Remove any stock FPGA drivers from XRT: `sudo rmmod xocl` and `sudo rmmod xclmgmt`. If the FPGA is already running Coyote, remove its driver: `sudo rmmod coyote_driver`.
1. Program the FPGA with `hw/build_hw/bitstreams/cyt_top.pdi`, using the Vivado Hardware Manager via the GUI or a custom script. An example TCL script to program the bitstream can be found [here](https://github.com/fpgasystems/hdev/blob/main/cli/program/flash_bitstream.tcl).
2. Rescan the PCIe devices (e.g., by removing the FPGA's PCIe device and rescanning the bus via `/sys/bus/pci`); this may require some tuning for your system. Alternatively, you can do a **warm** reboot of the system, which rescans PCIe but keeps the bitstream loaded.
3. Insert the driver using `sudo insmod coyote/driver/build/coyote_driver.ko`.

### Running the experiment
Coyote runs the console of the Arm cores over JTAG through `xsdb` which opens a terminal on the first Arm core and serves it on a TCP port. `scripts/run_arm.py` does this, logs in as `root` (password `root`) and runs the benchmarks of the [Experiment overview](#experiment-overview) one after the other. The boot of Linux waits until the console is open, so the script can be started any time after programming the card. From this folder, on the node with the card:
```bash
source <path-to-vivado>/settings64.sh    # for xsdb
python3 scripts/run_arm.py --cable <JTAG cable serial>
```
The run takes about 15 minutes. The options of `run_arm.py` are:
- `--cable` (default: any): the serial of the card's JTAG cable. It is needed if the node has several cards connected via JTAG, as on the HACC node above. In `xsdb`, `connect` followed by `jtag targets` lists the cables with their serials.
- `--out` (default `results/`): folder of the logs.
- `--login-timeout` (default 300 s) and `--timeout` (default 3600 s per benchmark).

The script appends the output of each benchmark to `tinymembench.log`, `multichase.log` (multichase and multiload) or `meabo.log` in `--out`, after a line with the command. It stops `xsdb` at the end, so that the card can be programmed again.

## Running on the BlueField-2
The BlueField-2 runs the same benchmarks natively on its Arm cores, under its own Linux (we used Ubuntu 22.04 with GCC 11.4). The DPU needs `make` and `gcc`, and a copy of this folder with the benchmarks in `arm/src/`. If the DPU has no access to GitHub, run `arm/fetch_benchmarks.sh` on the host and copy the folder afterwards. On the DPU, from this folder:
```bash
bash arm/fetch_benchmarks.sh    # unless arm/src/ was copied
bash scripts/run_bf2.sh
```
`run_bf2.sh` builds tinymembench, multichase and meabo with their own Makefiles and runs the commands of the paper: `tinymembench`, `multiload -n 5 -t <cores> -m 512M -l memcpy-libc -v` (and `memset-libc`), `multichase -m 512M -v` and `meabo -C <cores>`. `<cores>` is the number of online cores (`nproc`), i.e., 8 on the BlueField-2, as in the paper; `-c <cores>` overrides it, and `-o <folder>` changes the folder of the logs (default `results/bf2`). The run takes about 15 minutes.

The logs are then parsed on the host, from the artifact, after copying `results/bf2/` back into this folder:
```bash
python3 scripts/parse_arm.py --logs results/bf2 --device BlueField-2
```
The parser writes the CSVs of the BlueField-2 to `results/bf2/` and prints the tables with the VCK5000 column from `results/paper-src/`. The script should also run on a BlueField-3; in that case, use another folder and device name, e.g., `bash scripts/run_bf2.sh -o results/bf3` and `python3 scripts/parse_arm.py --logs results/bf3 --device BlueField-3`, which adds a BlueField-3 column to the tables.

## Parsing the results
`scripts/parse_arm.py` converts the logs of a run into one CSV per benchmark and prints Tables 5, 6 and 7. From this folder (the required Python packages are listed in `requirements.txt` at the root of the artifact):
```bash
python3 scripts/parse_arm.py            # results/*.log -> results/{tinymembench,multichase,multiload,meabo}.csv, then the tables
python3 scripts/parse_arm.py --paper    # the tables from results/paper-src/*.csv
```
With `--logs <folder>`, the logs are read from another folder and the CSVs are written there; `--device` (default `VCK5000`) is the device name in the CSV rows. The tables have one column per device. A device without rows in the new CSVs, such as the BlueField-2, is taken from `results/paper-src/`.

The CSVs have one row per measurement:

| CSV | Columns | Used in the tables |
|---|---|---|
| `tinymembench.csv` | `device, threads, memcpy_MBps, memset_MBps, random_read_64MiB_ns` | Table 5: all three values, with MB/s converted to GB/s |
| `multichase.csv` | `device, threads, memory_MiB, sample, latency_ns` | Table 6: the mean of the samples |
| `multiload.csv` | `device, load, threads, memory_MiB, sample, throughput_MiBps` | Table 6: the mean of the samples with the most threads, converted to GB/s |
| `meabo.csv` | `device, cores, phase, duration_ns` | Table 7: each phase in seconds, and their sum |

tinymembench reports MB/s with 1 MB = 10^6 bytes; multiload reports MiB/s.

## Additional information
- To use the console of the Arm cores by hand, start the same `xsdb` script, which prints the TCP port and serves the console until it is stopped with Ctrl+C:
  ```bash
  xsdb scripts/arm_jtag_console.tcl /tmp/arm_port <JTAG cable serial>
  telnet localhost <port>
  ```
  Close `xsdb` before programming the card again.
- multichase prints the minimum of its pointer-chase samples; Table 6 shows their mean.
