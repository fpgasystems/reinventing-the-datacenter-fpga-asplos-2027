# 3.1 PCIe performance (Fig. 1a)

This directory contains the hardware designs, software and plotting scripts for Fig. 1a of the paper, that is, the host-to-FPGA PCIe throughput benchmark (Section 3.1) on the Alveo U55C and the V80. Following the layout of the other experiments, `hw` contains the hardware design, `sw` is the host run-time to control the hardware and execute the benchmark, and `scripts` parses and plots the results.

## Table of contents
[Experiment overview](#experiment-overview)

[Folder structure](#folder-structure)

[Hardware synthesis](#hardware-synthesis)

[Software and driver compilation](#software-and-driver-compilation)

[Deploying and running the benchmark](#deploying-and-running-the-benchmark)

[Parsing and plotting the results](#parsing-and-plotting-the-results)

[Additional information](#additional-information)

## Experiment overview
The experiment measures the throughput of the PCIe link between an FPGA running Coyote and the host CPU. The Coyote vFPGA is a simple pass-through kernel, writing all incoming data from `axis_host_recv[0]` back to the host CPU via `axis_host_send[0]`. In software, we issue 32 `LOCAL_TRANSFER`s at a time (read from a host buffer, write back to a second host buffer), wait until all of them are completed and divide the number of bytes by the wall time of the run. The transfer size is swept from 256 B to 4 MiB and for every size the experiment does 10 warm-up runs and 50 benchmark runs.

Three configurations are compared:

| Configuration | Board | DMA | PCIe | System clock | CMake parameters |
|---|---|---|---|---|---|
| U55C | Alveo U55C | XDMA | Gen3 x16 | 250 MHz (default) | `-DFDEV_NAME=u55c` |
| V80 | Alveo V80 | QDMA | Gen4 x16 | 410 MHz | `-DFDEV_NAME=v80` |
| V80, bifurcated | Alveo V80 | 2x QDMA | 2x Gen5 x8 | 410 MHz | `-DFDEV_NAME=v80 -DPCIE_BIFURCATED=1` |

With `PCIE_BIFURCATED=1`, the build contains two shells, one per PCIe link, and each of them has its own copy of the pass-through vFPGA. The software then drives both devices at the same time (`--devices 2`).

**N.B.** A design targeting the VCK5000 can be built with `-DFDEV_NAME=vck5000` (Gen4x8, 250 MHz); however, it is not shown in Fig. 1a; instead, the results are used for the PCIe bars of the VCK5000 in Fig. 1b (Section 3.2).

## Folder structure
```
3.1_pci/
├── hw/                 # Pass-through vFPGA (hw/src/vfpga_top.svh) and its CMakeLists.txt
├── sw/                 # Software to execute the benchmark (sw/src/main.cpp)
├── scripts/plot_pci.py # Fig. 1a
├── results/            # CSVs of new runs
│   └── paper-src/      # The data behind the paper, as is
└── figures/            # Plots of new runs; figures/paper-src/ for the paper data
```

## Hardware synthesis
All builds follow Coyote's default CMake flow and require Vivado. The paper experiments were done with Vivado 2025.2, though any version between 2022.1 and 2026.1 should work for the U55C and any version between 2024.2 and 2026.1 should work for the V80. Note, however, that different versions may lead to different timing closure. In general, hardware builds take hours, so it's recommended to use `screen` or `tmux`, to make sure the build survives a lost connection. Do the following once per configuration:
```bash
source <path-to-vivado>/settings64.sh
cd hw
mkdir build_hw_u55c && cd build_hw_u55c
cmake ../ -DFDEV_NAME=u55c
make project && make bitgen
```

For the other configurations only the CMake call changes (use a separate build folder for each):
```bash
cmake ../ -DFDEV_NAME=v80                        # V80, Gen4x16
cmake ../ -DFDEV_NAME=v80 -DPCIE_BIFURCATED=1    # V80, 2x Gen5x8
cmake ../ -DFDEV_NAME=vck5000                    # VCK5000, only needed for Fig. 1b
```

Once complete, the bitstream can be found in `hw/build_hw_<name>/bitstreams/cyt_top.bit`. On the V80, a programmable device image is generated instead: `cyt_top.pdi`.

## Software and driver compilation
The benchmark is built like any other Coyote example, that is, with a simple CMake flow:
```bash
cd sw
mkdir build_sw && cd build_sw
cmake ../
make
```
The binary is `sw/build_sw/test`.

**N.B.** The software must be compiled on the node running the experiments. A common error is to compile the software on a build server and run it on a deployment server with an FPGA. This can, however, lead to the software crashing if the CPU or the OS differs between the two (due to illegal instruction exceptions). The same applies if two different nodes hold the U55C and the V80 (as is the case on the HACC); therefore, the software must be compiled on the node running the experiment.

The driver depends on the architecture of the FPGA. From the root of the artifact:
```bash
make -C coyote/driver TARGET_PLATFORM=ultrascale_plus    # U55C
make -C coyote/driver TARGET_PLATFORM=versal             # V80 and VCK5000
```
The driver module is then in `coyote/driver/build/coyote_driver.ko` and can be inserted with `insmod`.

## Deploying and running the benchmark
### Deploying on the ETHZ HACC
Unless otherwise noted, the experiments in the paper were conducted on the [AMD-ETHZ Heterogeneous Accelerated Compute Cluster (HACC)](https://systems.ethz.ch/research/data-processing-on-modern-hardware/hacc.html), which hosts nodes with varying FPGAs, including U55C, V80 and VCK5000. The HACC is generally publicly available to researchers who can apply for access through the [AMD University Program on HACCs](https://www.amd-haccs.io/). Resources on how to access the ETH HACC cluster, book nodes and configure experiments can be found in the ETH HACC [documentation](https://github.com/fpgasystems/hacc).

At the time of artifact preparation (December 2026), the experiments described in Section 3.1 can be conducted on the following nodes:
- U55C: hacc-u55c-*
- V80 Gen4x16: hacc-gpu-v80-(01|02)
- Bifurcated V80 2x Gen5x8: hacc-gpu-v80-(03|04)

**N.B.** To run the bifurcated experiment, the PCIe slot for the target device must be set to x8x8 with `sudo hdev-pcie set 1 x8x8`. Once the command is applied, the system must be rebooted for the change to take effect; for this, please use the command `sudo hdev reboot -c -y`. Once the experiments are done, please revert the system to the default state with `sudo hdev-pcie set 1 x16`.

The systems above are configured with Ubuntu 22.04 running Linux 6.8.0 and hugepages enabled; though the configuration of nodes is subject to change over time. Additionally, all nodes include Vivado, CMake and gcc.

Coyote already includes a helper script, `coyote/util/program_hacc_local.sh`, which programs the FPGA with a bitstream and inserts the driver:
```bash
bash coyote/util/program_hacc_local.sh <path-to-bitstream> <path-to-driver-ko> [<device>]
```
`<path-to-bitstream>` is the `cyt_top.bit` (U55C) or `cyt_top.pdi` (V80) from [Hardware synthesis](#hardware-synthesis). `<device>` is the hdev device number of the FPGA (default: 1). A successful completion of the FPGA programming and driver insertion can be checked via a call to
```bash
sudo dmesg
```

If the driver insertion and bitstream programming went correctly through, the last printed message should be `probe returning 0`. If you see this, your system is all ready to run the experiment, as described in [Running the experiment](#running-the-experiment).

**N.B.:** On hacc-gpu-v80-(03|04) the driver insertion can sometimes fail because the OS fails to assign all three BARs after PCIe rescanning. The solution is to: (1) program the FPGA with the bitstream, (2) do a warm reboot with `sudo hdev reboot -y` and (3) then insert the driver.

### Deploying on an independent set-up
Before deploying the experiment on an independent set-up, ensure the following system requirements are met:
- **FPGA**: AMD Alveo U55C or V80, also connected via JTAG to program the FPGA
- For the U55C, a server with a **PCIe Gen3 or newer slot with 16 lanes**
- For the V80 Gen4x16, a server with a **PCIe Gen4 or newer slot with 16 lanes**
- For the bifurcated V80, a server whose **PCIe slot can be set to x8x8** and supports **PCIe Gen5** 
- **Linux >= 5**; experiments conducted in the paper used **Linux 6.8 on Ubuntu 22.04 LTS**
- **CMake >= 3.16** and a C++ compiler (e.g., gcc, clang) supporting the **C++17 standard**
- **Vivado**, to build the hardware (described above) and program the FPGA via the Hardware Manager
- **Hugepages enabled**

The steps to follow when deploying the experiment on an independent set-up are:

0. Remove any stock FPGA drivers from AMI/XRT: `sudo rmmod ami` (V80 with AMI) or `sudo rmmod xocl` and `sudo rmmod xclmgmt` (U55C/VCK5000 with XRT). If the FPGA is already running Coyote, remove its driver: `sudo rmmod coyote_driver`.
1. Program the FPGA with the synthesized bitstream, using the Vivado Hardware Manager via the GUI or a custom script. The bitstream is `hw/build_hw_<name>/bitstreams/cyt_top.bit`; on Versal devices, the file extension is .pdi. An example TCL script to program the bitstream can be found [here](https://github.com/fpgasystems/hdev/blob/main/cli/program/flash_bitstream.tcl).
2. Rescan the PCIe devices (e.g., by removing the FPGA's PCIe device and rescanning the bus via `/sys/bus/pci`); this may require some tuning for your system. Alternatively, you can do a **warm** reboot of the system, which rescans PCIe but keeps the bitstream loaded.
3. Insert the driver using `sudo insmod coyote/driver/build/coyote_driver.ko`.

If the driver insertion and bitstream programming went correctly through, the last printed message in `sudo dmesg` should be `probe returning 0`. If you see this, your system is all ready to run the experiment.

### Running the experiment
From the `sw/build_sw` folder, run the benchmark for the bitstream that is loaded:
```bash
cd sw/build_sw
./test --board u55c --gen 3 --clock 250 --out ../../results
./test --board v80  --gen 4 --clock 410 --out ../../results
./test --board v80  --gen 5 --clock 410 --devices 2 --out ../../results    # bifurcated
```
The options are:
- `--board`, `--gen`, `--clock` (required): board, PCIe generation and shell clock in MHz of the programmed bitstream. These only label the CSV, so they have to match what is loaded.
- `--devices` (default: 1): number of Coyote devices that are driven concurrently, devices 0 to N-1. For the bifurcated V80, these are the two links; make sure the host has no other Coyote device before them. Otherwise, keep the default option of 1.
- `--out` (default: `.`): folder of the CSV.

The VCK5000 is run the same way, `--board vck5000 --gen 4 --clock 250`.

## Parsing and plotting the results
The benchmark writes one CSV per configuration, `results/pci_<board>_gen<gen>_<devices>dev.csv`, with one row per transfer size: `board, pcie_gen, clock_MHz, mode, devices, size_B, n_in_flight, n_runs, throughput_mean_GiBps, throughput_std_GiBps`. No parsing is needed. To plot, from this folder (the required Python packages are listed in `requirements.txt` at the root of the artifact):
```bash
python3 scripts/plot_pci.py            # results/*.csv -> figures/pci_throughput.{pdf,png}
python3 scripts/plot_pci.py --paper    # results/paper-src/*.csv -> figures/paper-src/pci_throughput.{pdf,png}
```
The second command regenerates Fig. 1a from the data behind the paper. Rows with `board` other than `u55c` and `v80` (e.g., `vck5000`) are skipped by the plot.

## Additional information
- As described in the paper, throughput is calculated as S / t, where S = devices x 32 x transfer size is the number of bytes sent to the FPGA in one timed run, and t is the wall time of that run. The same number of bytes is written back, so the traffic on the link is in fact 2S / t. Values are in GiB/s.
- After every size, the software compares the destination with the source buffer and aborts on a mismatch. This check ensures functional correctness.
