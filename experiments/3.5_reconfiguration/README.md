# 3.5 Reconfiguration performance (Fig. 5, Fig. 7)

This directory contains the hardware, software and plotting scripts for the reconfiguration experiments of Section 3.5 of the paper, measuring how long it takes to partially reconfigure a vFPGA with Dynamic Function eXchange (DFX) on the Alveo U55C and the V80, a well as how large the partial images / bitstreams are. Following the layout of the other experiments, `hw` contains the hardware design, `sw` is the host run-time to control the hardware and execute the benchmark, and `scripts` parses and plots the results.

## Table of contents
[Experiment overview](#experiment-overview)

[Folder structure](#folder-structure)

[Hardware synthesis](#hardware-synthesis)

[Software and driver compilation](#software-and-driver-compilation)

[Deploying and running the benchmark](#deploying-and-running-the-benchmark)

[Parsing and plotting the results](#parsing-and-plotting-the-results)

[Additional information](#additional-information)

## Experiment overview
A single vFPGA is reconfigured with a new application while the rest of the shell keeps running. We vary

- the device: U55C (UltraScale+, reconfigured through the ICAP) and V80 (Versal, reconfigured through the PMC);
- the size of the floorplan of the vFPGA: 200k, 400k, 600k and 800k LUTs;
- the application: AES encryption (`aes`), HyperLogLog (`hll`) and vector distance (`dist`), so that the results are not specific to one application;
- the image: compressed or uncompressed partial bitstream / PDI.

That is one build per (device, app, floorplan), 2 x 3 x 4 = 24 builds. Each build produces both a compressed and an uncompressed image of the vFPGA. The latency is measured by the Coyote driver, from the start of the transfer of the image to the end-of-startup interrupt. After every reconfiguration, the software also runs a small input through the new application and checks the output against a software reference, to make sure that the right design was loaded.

The designs are configured as follows; all parameters are set in `hw/CMakeLists.txt`:

| App (`TARGET_APP`) | Streams (`N_STRM_AXI`) | Boards | Floorplans (`LUT_K`) | CMake parameters |
|---|---|---|---|---|
| `aes` | 3 | Alveo U55C, V80 | 200, 400, 600, 800 | `-DFDEV_NAME=<u55c\|v80> -DTARGET_APP=aes -DLUT_K=<size>` |
| `hll` | 1 | Alveo U55C, V80 | 200, 400, 600, 800 | `-DFDEV_NAME=<u55c\|v80> -DTARGET_APP=hll -DLUT_K=<size>` |
| `dist` | 5 | Alveo U55C, V80 | 200, 400, 600, 800 | `-DFDEV_NAME=<u55c\|v80> -DTARGET_APP=dist -DLUT_K=<size>` |

In all builds, the shell runs at 250 MHz (`SCLK_F`) and the vFPGA at 100 MHz (`ACLK_F`); the V80 uses PCIe Gen5. The floorplan of the vFPGA is `hw/floorplans/fplan_<device>_<LUT_K>k.xdc`, and every build generates both the compressed and the uncompressed partial image.

## Folder structure
```
3.5_reconfiguration/
├── hw/
│   ├── CMakeLists.txt      # one build per (FDEV_NAME, TARGET_APP, LUT_K)
│   ├── apps/{aes,hll,dist}/
│   └── floorplans/         # fplan_<device>_<LUT_K>k.xdc
├── sw/                     # benchmark: reconfigures and checks the app (sw/src/main.cpp, reference.hpp)
├── scripts/
│   ├── build_all.py            # runs the 24 hardware builds, several at a time
│   ├── run_reconfig_bench.py   # runs the benchmark, reads the latency from the kernel log
│   ├── extract_sizes.py        # size of the partial images of the builds
│   ├── plot_reconfig_latency.py, plot_bitstream_sizes.py
│   └── verify_floorplans.tcl   # LUTs in the floorplan of a routed build
├── results/                # CSVs of new runs
│   └── paper-src/          # The data behind the paper, as is
└── figures/                # Plots of new runs; figures/paper-src/ for the paper data
```

## Hardware synthesis
All builds follow Coyote's default CMake flow and require Vivado. The paper experiments were done with Vivado 2025.2, though any version between 2022.1 and 2026.1 should work for the U55C and any version between 2024.2 and 2026.1 should work for the V80. Note, however, that different versions may lead to different timing closure. In general, hardware builds take hours, so it's recommended to use `screen` or `tmux`, to make sure the build survives a lost connection.

There is one build per (device, app, floorplan), 24 in total. The scripts expect the build folders in `hw/builds/`, named `build_<device>_<app>_<LUT_K>k`. For the first one, where `<3.5_reconfiguration>` is the path to this folder:
```bash
source <path-to-vivado>/settings64.sh
cd <3.5_reconfiguration>/hw
mkdir -p builds/build_u55c_aes_200k && cd builds/build_u55c_aes_200k
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=aes -DLUT_K=200
make project && make bitgen
```

For the other builds, only the build folder and the CMake call change:
```bash
# U55C
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=aes -DLUT_K=200    # builds/build_u55c_aes_200k
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=aes -DLUT_K=400    # builds/build_u55c_aes_400k
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=aes -DLUT_K=600    # builds/build_u55c_aes_600k
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=aes -DLUT_K=800    # builds/build_u55c_aes_800k
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=hll -DLUT_K=200    # builds/build_u55c_hll_200k
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=hll -DLUT_K=400    # builds/build_u55c_hll_400k
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=hll -DLUT_K=600    # builds/build_u55c_hll_600k
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=hll -DLUT_K=800    # builds/build_u55c_hll_800k
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=dist -DLUT_K=200   # builds/build_u55c_dist_200k
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=dist -DLUT_K=400   # builds/build_u55c_dist_400k
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=dist -DLUT_K=600   # builds/build_u55c_dist_600k
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=dist -DLUT_K=800   # builds/build_u55c_dist_800k

# V80
cmake ../../ -DFDEV_NAME=v80 -DTARGET_APP=aes -DLUT_K=200     # builds/build_v80_aes_200k
cmake ../../ -DFDEV_NAME=v80 -DTARGET_APP=aes -DLUT_K=400     # builds/build_v80_aes_400k
cmake ../../ -DFDEV_NAME=v80 -DTARGET_APP=aes -DLUT_K=600     # builds/build_v80_aes_600k
cmake ../../ -DFDEV_NAME=v80 -DTARGET_APP=aes -DLUT_K=800     # builds/build_v80_aes_800k
cmake ../../ -DFDEV_NAME=v80 -DTARGET_APP=hll -DLUT_K=200     # builds/build_v80_hll_200k
cmake ../../ -DFDEV_NAME=v80 -DTARGET_APP=hll -DLUT_K=400     # builds/build_v80_hll_400k
cmake ../../ -DFDEV_NAME=v80 -DTARGET_APP=hll -DLUT_K=600     # builds/build_v80_hll_600k
cmake ../../ -DFDEV_NAME=v80 -DTARGET_APP=hll -DLUT_K=800     # builds/build_v80_hll_800k
cmake ../../ -DFDEV_NAME=v80 -DTARGET_APP=dist -DLUT_K=200    # builds/build_v80_dist_200k
cmake ../../ -DFDEV_NAME=v80 -DTARGET_APP=dist -DLUT_K=400    # builds/build_v80_dist_400k
cmake ../../ -DFDEV_NAME=v80 -DTARGET_APP=dist -DLUT_K=600    # builds/build_v80_dist_600k
cmake ../../ -DFDEV_NAME=v80 -DTARGET_APP=dist -DLUT_K=800    # builds/build_v80_dist_800k
```

Once complete, the full image is in `bitstreams/cyt_top.bit` (U55C) or `bitstreams/cyt_top.pdi` (V80) of the build folder, and the partial images in `bitstreams/config_0/`: `vfpga_c0_0.{bin,pdi}` (compressed) and `vfpga_c0_0_uncompressed.{bin,pdi}`; `.bin` on the U55C and `.pdi` on the V80.

Since running 24 builds by hand is tedious, `scripts/build_all.py` automates them. It runs `cmake`, `make project` and `make bitgen` for every selected (device, app, floorplan) in the right build folder, `-j` builds at the same time, writes the logs and a `status.txt` into each build folder, and prints a summary once all builds have finished. An omitted option means all of its values; for example, from this folder:
```bash
python3 scripts/build_all.py -j 8 -d u55c                    # all 12 U55C builds, 8 at a time
python3 scripts/build_all.py -j 2 -d v80 -a hll -l 200 400   # only V80 hll at 200k and 400k
```
The Vivado version (`-v`, default 2025.2) is sourced from `--xilinx-dir` (default `/tools/Xilinx`). An existing build folder is not overwritten, unless `--clean` is passed. Each build needs a lot of memory, so choose `-j` according to the RAM of the machine.

To check how many LUTs each floorplan contains (one app per floorplan is enough, since all apps of a device and size share it), from this folder:
```bash
vivado -mode batch -nojournal -nolog -source scripts/verify_floorplans.tcl -tclargs hw/builds/build_*_hll_*/checkpoints/config_0/shell_routed_c0.dcp | grep ^build_
```

## Software and driver compilation
```bash
cd sw
mkdir build_sw && cd build_sw
cmake ../
make
```
The binary is `sw/build_sw/test`. It takes the partial image (`--bitstream`), the app in it (`--app`, `aes`, `hll` or `dist`) and the number of repetitions (`--iters`, default 5). It loads the partial image into vFPGA 0 `--iters` times and, after each reconfiguration, runs a small input through the app and compares the output to a software reference, printing `PASS` or `FAIL`. Note, the binary itself does not measure the latency: the Coyote driver times each reconfiguration, from the start of the transfer of the image to the end-of-startup interrupt, and prints it to the kernel log. Therefore, in practice, the binary is not started by hand, but by `scripts/run_reconfig_bench.py`, which picks the right partial image and app from the build folder, runs the binary, reads the reconfiguration times from `sudo dmesg` and writes them to a CSV (see [Running the experiment](#running-the-experiment)).

**N.B.** The software must be compiled on the node running the experiments. A common error is to compile the software on a build server and run it on a deployment server with an FPGA. This can, however, lead to the software crashing if the CPU or the OS differs between the two (due to illegal instruction exceptions). The same applies if two different nodes hold the U55C and the V80 (as is the case on the HACC); therefore, the software must be compiled on the node running the experiment.

The driver, from the root of the artifact:
```bash
make -C coyote/driver TARGET_PLATFORM=ultrascale_plus    # U55C
make -C coyote/driver TARGET_PLATFORM=versal             # V80
```
The module is in `coyote/driver/build/coyote_driver.ko`. The driver has to be built with `COYOTE_DEBUG=1` (the default), since the latency is read from its kernel log.

## Deploying and running the benchmark
### Deploying on the ETHZ HACC
Unless otherwise noted, the experiments in the paper were conducted on the [AMD-ETHZ Heterogeneous Accelerated Compute Cluster (HACC)](https://systems.ethz.ch/research/data-processing-on-modern-hardware/hacc.html), which hosts nodes with varying FPGAs, including U55C, V80 and VCK5000. The HACC is generally publicly available to researchers who can apply for access through the [AMD University Program on HACCs](https://www.amd-haccs.io/). Resources on how to access the ETH HACC cluster, book nodes and configure experiments can be found in the ETH HACC [documentation](https://github.com/fpgasystems/hacc).

At the time of artifact preparation (December 2026), the experiments described in Section 3.5 can be conducted on the following nodes:
- U55C: hacc-u55c-*
- V80: hacc-gpu-v80-(03|04).

**N.B.:** The reconfiguration experiments are configured with PCIe Gen 5 which is not available on hacc-gpu-v80-(01|02), so please use hacc-gpu-v80-(03|04).

**N.B.:** On hacc-gpu-v80-(03|04) the driver insertion can sometimes fail because the OS fails to assign all three BARs after PCIe rescanning. The solution is to: (1) program the FPGA with the bitstream, (2) do a warm reboot with `sudo hdev reboot -y` and (3) then insert the driver.
 
The systems above are configured with Ubuntu 22.04 running Linux 6.8.0 and hugepages enabled; though the configuration of nodes is subject to change over time. Additionally, all nodes include Vivado, CMake and gcc.

Coyote already includes a helper script, `coyote/util/program_hacc_local.sh`, which programs the FPGA with a bitstream and inserts the driver:
```bash
bash coyote/util/program_hacc_local.sh <path-to-bitstream> <path-to-driver-ko> [<device>]
```
For every build, `<path-to-bitstream>` is the `cyt_top.bit` (U55C) or `cyt_top.pdi` (V80) of the build. `<device>` is the hdev device number of the FPGA (default: 1). A successful completion of the FPGA programming and driver insertion can be checked via a call to
```bash
sudo dmesg
```

If the driver insertion and bitstream programming went correctly through, the last printed message should be `probe returning 0`. If you see this, your system is all ready to run the experiment, as described in [Running the experiment](#running-the-experiment).

**N.B.** The driver waits for the end-of-startup of the FPGA after a reconfiguration; for the experiment, we set this wait to 250000 cycles (1.25 ms), which `program_hacc_local.sh` does not pass to the driver. So, on the U55C, insert the driver once more with the parameter:
```bash
sudo rmmod coyote_driver
sudo insmod <path-to-driver-ko> eost=250000
```
The parameter has to be given when the module is inserted. Writing it later through `/sys/kernel/coyote_sysfs_0/cyt_attr_eost` only changes the value that is reported. On the V80, the completion comes from the PMC and the parameter has no effect.

### Deploying on an independent set-up
Before deploying the experiment on an independent set-up, ensure the following system requirements are met:
- **FPGA**: AMD Alveo U55C or V80, also connected via JTAG to program the FPGA
- A **PCIe Gen5** server, as the V80 in this example is configured in Gen5x8 mode. Altenratively, a **Gen4x16** server should work but will require a slightly different hardware build - please pass `-DPCIE_GEN=4` to the CMake configuration of the V80 builds. Note, that this configuration is untested and results may vary. 
- **Linux >= 5**; experiments conducted in the paper used **Linux 6.8 on Ubuntu 22.04 LTS**
- **CMake >= 3.16** and a C++ compiler (e.g., gcc, clang) supporting the **C++17 standard**
- **Vivado**, to build the hardware (described above) and program the FPGA via the Hardware Manager
- **Hugepages enabled**

The steps to follow when deploying the experiment on an independent set-up are:

0. Remove any stock FPGA drivers from AMI/XRT: `sudo rmmod ami` (V80 with AMI) or `sudo rmmod xocl` and `sudo rmmod xclmgmt` (U55C/VCK5000 with XRT). If the FPGA is already running Coyote, remove its driver: `sudo rmmod coyote_driver`.
1. Program the FPGA with the synthesized bitstream, using the Vivado Hardware Manager via the GUI or a custom script. Program the full image of the build, `bitstreams/cyt_top.bit` (U55C) or `bitstreams/cyt_top.pdi` (V80). An example TCL script to program the bitstream can be found [here](https://github.com/fpgasystems/hdev/blob/main/cli/program/flash_bitstream.tcl).
2. Rescan the PCIe devices (e.g., by removing the FPGA's PCIe device and rescanning the bus via `/sys/bus/pci`); this may require some tuning for your system. Alternatively, you can do a **warm** reboot of the system, which rescans PCIe but keeps the bitstream loaded.
3. Insert the driver using `sudo insmod coyote/driver/build/coyote_driver.ko eost=250000`. On the U55C, `eost=250000` sets the end-of-startup wait used in the paper; see the note in the previous section.

If the driver insertion and bitstream programming went correctly through, the last printed message in `sudo dmesg` should be `probe returning 0`. If you see this, your system is all ready to run the experiment.

### Running the experiment
From this folder, for each build, run both image types:
```bash
python3 scripts/run_reconfig_bench.py hw/builds/build_u55c_aes_200k                  # compressed
python3 scripts/run_reconfig_bench.py hw/builds/build_u55c_aes_200k --uncompressed
```
The options of `run_reconfig_bench.py` are `--uncompressed` (default: compressed image), `--iters` (default 5), `--bench` (default `sw/build_sw/test`) and `--out` (default `results/`). The script runs the benchmark on `bitstreams/config_0/vfpga_c0_0{,_uncompressed}.{bin,pdi}` of the build and reads the time of each reconfiguration from the kernel log (it calls `sudo dmesg`). If the check of the application fails after a reconfiguration, the script stops without writing a CSV.

## Parsing and plotting the results
`run_reconfig_bench.py` writes one CSV per build and image type, `results/dfx_<device>_<app>_<LUT_K>k_<compressed|uncompressed>.csv`, one row per reconfiguration: `timestamp, device, lut_k, app, compressed, iteration, latency_us, eost_cycles`. The sizes of the partial images are extracted from the build folders:
```bash
python3 scripts/extract_sizes.py hw/builds > results/sizes.csv    # device, lut_k, app, compressed, size_B
```
Then plot (the required Python packages are listed in `requirements.txt` at the root of the artifact):
```bash
python3 scripts/plot_reconfig_latency.py            # Fig. 5: results/dfx_*.csv, results/sizes.csv -> figures/reconfiguration_latency.{pdf,png}
python3 scripts/plot_bitstream_sizes.py             # Fig. 7: results/sizes.csv -> figures/reconfiguration_bitstream_size.{pdf,png}

python3 scripts/plot_reconfig_latency.py --paper    # results/paper-src/ -> figures/paper-src/reconfiguration_latency.{pdf,png}
python3 scripts/plot_bitstream_sizes.py --paper     # results/paper-src/sizes.csv -> figures/paper-src/reconfiguration_bitstream_size.{pdf,png}
```
Both scripts also print the values they plot.

## Additional information
- The bars of Fig. 5 are the mean over the three apps of the mean latency of each app, the error bars are the standard deviation over the apps. The lines are the latency divided by the theoretical minimum, averaged over the apps. The minimum is the image size divided by the configuration bandwidth (AMD UG909): on the U55C, the loaded image (compressed or not) at 800 MB/s (ICAP); on the V80, the uncompressed size at 3.2 GB/s for compressed images and 6.4 GB/s for uncompressed ones, since Versal counts the bandwidth on uncompressed data.
