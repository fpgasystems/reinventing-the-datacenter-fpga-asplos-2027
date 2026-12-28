# Artifact for "Reinventing the Data Center FPGA" (ASPLOS'27)

This repository contains the artifact for the paper *Reinventing the Data Center FPGA* (ASPLOS'27) by B. Ramhorst, H. Tan et al. It includes all the hardware designs, software benchmarks and helper scripts to re-run the experiments and regenerate every figure and table of the paper's evaluation (Sections 3 and 4). Additionally, it includes an extended version of [Coyote](https://github.com/fpgasystems/Coyote) which, in addition to supporting UltraScale+ FPGAs (U55C, U250, U280, U200), also supports Versal V80 and VCK5000 FPGAs, as described in the paper.

## Table of contents
[Repository structure](#repository-structure)

[Overview of the experiments](#overview-of-the-experiments)

[Requirements](#requirements)

[Getting started](#getting-started)

[Workflow](#workflow)

[Deployment](#deployment)

[Common issues](#common-issues)

[Long-term artifact availability](#long-term-artifact-availability)

[More information & FAQ](#more-information--faq)

[Citation](#citation)

[License](#license)

## Repository structure
```
├── coyote/                 # git submodule, Coyote with the Versal extensions (branch artefacts/asplos-2027)
├── common/
│   ├── cmake/              # artifact.cmake, points the experiments to coyote/
│   └── python/             # plot_style.py and units.py, shared by all plotting scripts
├── experiments/
│   ├── 3.1_pci/
│   ├── 3.2_ddr/
│   ├── 3.3_hbm/
│   ├── 3.4_frequency/
│   ├── 3.5_reconfiguration/
│   ├── 4.1_arm/
│   ├── 4.2_aie/
│   └── 4.3_hardening/      # includes libstf as a git submodule (crossbar/libstf)
├── requirements.txt        # Python packages for parsing and plotting
└── LICENSE
```
All experiments follow the same structure, similar to the examples in Coyote: `hw/` contains the hardware design (one or more vFPGAs and their CMake configuration), `sw/` is the host software to control the hardware and execute the benchmark, `scripts/` runs the benchmarks, parses the results and plots them, `results/` holds the CSVs (`results/paper-src/` the data behind the paper) and `figures/` the plots. Experiments with several parts have one sub-folder per part, each with the same structure.

### Coyote and its extension to Versal
All hardware designs in this artifact are built on [Coyote](https://github.com/fpgasystems/Coyote), an open-source shell for FPGAs, which provides multi-tenancy, shared virtual memory with the host, virtualized access to card memory (DDR, HBM), networking (RDMA, TCP/IP) and run-time reconfiguration. Coyote originally targeted the UltraScale+ devices (U55C, U200, U250, U280). For this paper, we extended Coyote to two Versal devices, the AMD Alveo V80 and the AMD VCK5000. In short, we added:
- Data movement between the host and the vFPGAs via the QDMA (PCIe Gen4 and Gen5), including PCIe bifurcation on the V80, where each of the two Gen5x8 links has its own QDMA and its own shell.
- Access to the HBM of the V80 and the DDR of both cards, through the NoC.
- Partial reconfiguration of the vFPGAs via the PMC.
- An interface to the Arm cores, which run Linux next to Coyote and share memory and interrupts with the vFPGAs.
- An AI Engine service on the VCK5000, where the AI Engines receive their data from a vFPGA.

Those interested in the specific implementations or design choices of the V80 and VCK5000 abstractions should refer to the following pull requests (PRs), in addition to the existing [Coyote documentation](https://fpgasystems.github.io/Coyote/) and the paper's description:

| Feature | Pull request |
|---|---|
| V80 support: QDMA, HBM, partial reconfiguration | [#193](https://github.com/fpgasystems/Coyote/pull/193) |
| VCK5000 support: CPM PCIe, DDR | [#228](https://github.com/fpgasystems/Coyote/pull/228) |
| PCIe bifurcation on the V80 (2x Gen5x8, two shells) | [#314](https://github.com/fpgasystems/Coyote/pull/314) |
| DDR card memory on the V80 | [#310](https://github.com/fpgasystems/Coyote/pull/310) |
| AI Engine service on the VCK5000 | [#328](https://github.com/fpgasystems/Coyote/pull/328) |
| Arm cores of the V80 and VCK5000 | [#332](https://github.com/fpgasystems/Coyote/pull/332) |

All existing Coyote examples work on both UltraScale+ and Versal (V80, VCK5000) devices and can be run without any code modifications; only the target device changes (`-DFDEV_NAME=<u55c|v80|vck5000>`). Additionally, we added two new examples: [Example 14](https://github.com/fpgasystems/Coyote/tree/artefacts/asplos-2027/examples/14_aie_matmul), a matrix multiplication on the AI Engines of the VCK5000, and [Example 15](https://github.com/fpgasystems/Coyote/tree/artefacts/asplos-2027/examples/15_arm_cores), which shows how to deploy software on the Arm cores of the V80 and VCK5000 and how the Arm cores exchange control and data with the vFPGAs.

The `coyote/` submodule points to the branch `artefacts/asplos-2027` of Coyote, which fixes the version of Coyote used throughout the artifact. Each experiment points to it through `common/cmake/artifact.cmake`. Two experiments additionally use other versions of Coyote: Section 3.4 can build the exact Coyote commits of the paper's builds (see its README), and the crossbar study of Section 4.3 is built with the version of Coyote pinned by libstf.

### Submodules
| Path | Repository | Version | Used by |
|---|---|---|---|
| `coyote/` | [fpgasystems/Coyote](https://github.com/fpgasystems/Coyote) | branch `artefacts/asplos-2027` | all experiments |
| `experiments/4.3_hardening/crossbar/libstf/` | [fpgasystems/libstf](https://github.com/fpgasystems/libstf) | commit `f7276f8` (with its own Coyote in `libstf/coyote/`) | Section 4.3 |

## Overview of the experiments
Each subsection of the paper has its own folder in `experiments/`, with a README describing what the experiment measures, how the hardware and the software are built and how to deploy, run, parse and plot the results.

| Section | Experiment | Paper item | Devices | FPGA needed |
|---|---|---|---|---|
| [3.1](experiments/3.1_pci) | Host-to-FPGA PCIe throughput, including the bifurcated V80 (2x Gen5x8) | Fig. 1a | U55C, V80 | Yes |
| [3.2](experiments/3.2_ddr) | Throughput of the on-board DDR next to host memory over PCIe, and the latency of a single 4 KiB read | Fig. 1b | V80, VCK5000 | Yes |
| [3.3](experiments/3.3_hbm) | HBM on the V80: scaling with the number of NoC master units, routing congestion, request size and stride for two address maps, concurrent reads and writes. Energy efficiency of the U55C and V80 compared to the NVIDIA L4, NVIDIA H100 NVL and AMD MI210 GPUs | Fig. 2b, Fig. 3, Table 1 (V80); Fig. 4 (U55C, V80, GPUs) | V80, U55C, L4, H100 NVL, MI210 | Yes |
| [3.4](experiments/3.4_frequency) | Timing closure across Vivado versions and effort levels, and under minor changes to the design | Tables 3, 4 | U55C, V80 | No |
| [3.5](experiments/3.5_reconfiguration) | Partial reconfiguration (DFX) latency and the size of the partial bitstreams, across varying floorplans and compression settings | Fig. 5, Fig. 7 | U55C, V80 | Yes |
| [4.1](experiments/4.1_arm) | Benchmark of the ARM cores on FPGAs, including memory bandwidth, latency and typical kernel evaluation, compared to the ARM cores of a BlueField-2 DPU | Tables 5, 6, 7 | VCK5000, BlueField-2 | Yes |
| [4.2](experiments/4.2_aie) | GEMM on the AI Engines of the VCK5000, fed by a vFPGA from the card memory, in five number formats, compared to the GPU of an NVIDIA Jetson Thor | Table 8 | VCK5000, Jetson Thor | Yes |
| [4.3](experiments/4.3_hardening) | Area and routing utilization of soft crossbars, as a function of the number of ports and the data width | Fig. 6 | U55C | No |

For every figure and table, the data behind the paper is included in the experiment's `results/paper-src/`, so all figures can be re-generated without any FPGA (see [Workflow](#workflow)). Sections 3.4 and 4.3 do not need an FPGA at all; their results are read from the reports of the hardware builds.

## Requirements
### Hardware
**FPGAs.** All FPGAs must also be connected to their host via JTAG (USB), to program them with the Vivado Hardware Manager.

| FPGA | Needed for | PCIe slot |
|---|---|---|
| AMD Alveo U55C | Sections 3.1, 3.5; Fig. 4 (Section 3.3) | PCIe Gen3 (or newer) x16 |
| AMD Alveo V80 | Sections 3.1, 3.2, 3.3 | PCIe Gen4 (or newer) x16 |
| AMD Alveo V80 | Section 3.1, bifurcated configuration (2x Gen5x8) | PCIe Gen5 x16, which can be set to x8x8 |
| AMD Alveo V80 | Section 3.5 | PCIe Gen5 x16 |
| AMD VCK5000 | Sections 3.2, 4.1, 4.2 | PCIe Gen4 (or newer) x16; the shell uses Gen4x8 |

**GPUs and other devices.**
- NVIDIA **L4**, NVIDIA **H100 NVL** and AMD **MI210**: energy efficiency comparison (Fig. 4, Section 3.3).
- NVIDIA **Jetson Thor**: GEMM comparison with the AI Engines (Table 8, Section 4.2).
- NVIDIA **BlueField-2**: comparison with the Arm cores (Tables 5–7, Section 4.1); its logs from the paper are included in `experiments/4.1_arm/results/paper-src/`.

**Build servers.** x86-64 servers with Vivado installed (see below), with about **16–32 GB of RAM per build** running in parallel. Sections 3.4 and 4.3 only need a build server.
- **Storage per build:** a typical Coyote build takes **1–3.5 GB**. The Linux image of Section 4.1 additionally takes about 31 GB.
- **Storage for all experiments:** reproducing all experiments takes about 150 builds (76 of them for Tables 3 and 4), so about **300–350 GB** if all builds are kept.

Unless otherwise noted, the experiments in the paper were conducted on the [AMD-ETHZ Heterogeneous Accelerated Compute Cluster (HACC)](https://systems.ethz.ch/research/data-processing-on-modern-hardware/hacc.html), which provides all of the above. Each README lists the HACC nodes for its experiment and describes how to deploy on an independent set-up (see also [Deployment](#deployment)).

### Software
- **AMD Vivado and Vitis 2025.2**, unless noted otherwise in the experiment's README. Additionally:
  - Table 3 (Section 3.4): Vivado **2022.2, 2023.2, 2024.1, 2024.2 and 2025.1**;
  - crossbar study (Section 4.3): Vivado **2024.2**;
  - Arm cores (Section 4.1): **PetaLinux 2025.2**.

  All of these must be downloaded from [AMD's official download page](https://www.xilinx.com/support/download.html).
- **Host software:** CMake >= 3.16, a **C++17** compiler and Boost.
- **Operating system and driver:** **Linux >= 5** with the kernel headers of the deployment node, to build the Coyote driver, and **hugepages enabled**. The deployment nodes in the paper run **Ubuntu 22.04 with Linux 6.8**.
- **Parsing and plotting:** Python >= 3.10 with the packages in `requirements.txt`.
- **GPU and FPGA baselines:** AMD xbtest (FPGAs, Fig. 4), CUDA (NVIDIA GPUs, Fig. 4) and ROCm (AMD GPU, Fig. 4); CUDA 13.2 on the Jetson Thor (Table 8).
- **Privileges:** root access is not required, but the user must be able to insert (`sudo insmod`) and remove (`sudo rmmod`) a driver, perform a PCIe rescan / hot-plug or a warm reboot, and program the FPGA with the Vivado Hardware Manager.

## Getting started
Clone the repository with its submodules:
```bash
git clone --recurse-submodules https://github.com/fpgasystems/reinventing-the-datacenter-fpga-asplos-2027.git
```
If the repository was cloned without `--recurse-submodules`, initialize the submodules from its root:
```bash
git submodule update --init --recursive
```

Then, install the Python packages for parsing and plotting, e.g., in a virtual environment:
```bash
python3 -m venv env
source env/bin/activate
pip install -r requirements.txt
```

To check that everything is in place, the figures of the paper can be re-generated from the included data, for example for Fig. 1a:
```bash
cd experiments/3.1_pci
python3 scripts/plot_pci.py --paper
```

## Workflow
Every experiment follows the same steps, which are described in detail, with the exact commands, in the experiment's README:

1. **Hardware synthesis** (on a build server; takes hours, so use `screen` or `tmux`). All designs follow Coyote's CMake flow:
   ```bash
   cd experiments/<experiment>/hw && mkdir build_hw && cd build_hw
   source <path-to-vivado>/settings64.sh
   cmake ../ -DFDEV_NAME=<u55c|v80|vck5000>
   make project && make bitgen
   ```
   Experiments with many builds (Sections 3.4, 3.5 and 4.3) include a script that runs them in parallel.
2. **Software and driver compilation** (on the node with the FPGA):
   ```bash
   cd experiments/<experiment>/sw && mkdir build_sw && cd build_sw
   cmake ../ && make

   cd coyote/driver && make TARGET_PLATFORM=<ultrascale_plus|versal>
   ```
3. **Deployment:** program the FPGA with the bitstream / PDI and insert the driver, see [Deployment](#deployment).
4. **Running the experiment:** the experiment's run script goes through all configurations and writes the results as CSVs to `results/`. The exact details on how to run each experiment are given in the experiment's README.
5. **Parsing and plotting:** `scripts/plot_*.py` reads `results/` and writes the figure to `figures/`; with `--paper`, it reads `results/paper-src/` instead and re-generates the figure of the paper.

Since the results are stored in the same format as the data behind the paper, they can be compared directly. Throughput and latency vary slightly between runs and machines. Timing results (Section 3.4) depend on the exact Vivado version and netlist; see the README of Section 3.4 for how to reproduce the exact numbers of the paper.

## Deployment
Sections 3.4 and 4.3 only need a build server. All other experiments need a server with the respective FPGA (or GPU, for Fig. 4). The README of each experiment has the exact steps for its devices; the following gives an overview.

### Deploying on the ETHZ HACC
Unless otherwise noted, the experiments in the paper were conducted on the [AMD-ETHZ Heterogeneous Accelerated Compute Cluster (HACC)](https://systems.ethz.ch/research/data-processing-on-modern-hardware/hacc.html), which hosts nodes with varying FPGAs, including U55C, V80 and VCK5000. The HACC is generally publicly available to researchers who can apply for access through the [AMD University Program on HACCs](https://www.amd-haccs.io/). Resources on how to access the ETH HACC cluster, book nodes and configure experiments can be found in the ETH HACC [documentation](https://github.com/fpgasystems/hacc). To program Coyote's bitstreams over JTAG, users additionally need to be members of the `vivado_developers` group, which can be requested via email to hacc@ethz.ch. Any other questions about the infrastructure should also be sent to this address (see the [contact page](https://github.com/fpgasystems/hacc/blob/main/docs/contact.md) for the subject tags).

The ETHZ HACC has both build servers and deployment nodes. The bitstreams can be synthesised on any of the build servers (hacc-build-01, -02, -03), which don't need to be booked; users can simply SSH into them and load the target Vivado version with module:
```bash
ssh <username>@hacc-build-01.inf.ethz.ch
module load vivado/<target-version>
```
Since the builds take quite a bit of space, they should be done in the scratch folder, `/mnt/scratch/<your-username>/<target-folder>`. The scratch folder is NFS-attached, so the bitstreams can also be directly accessed from the deployment nodes, without having to be copied. The deployment nodes, which host the FPGAs, must be booked through the [ETH HACC booking page](https://hacc-booking.inf.ethz.ch).

At the time of artifact preparation (December 2026), the experiments can be conducted on the following nodes:

| Section | Device | Nodes |
|---|---|---|
| 3.1 | U55C | hacc-u55c-* |
| 3.1 | V80 Gen4x16 | hacc-gpu-v80-(01\|02) |
| 3.1 | Bifurcated V80 2x Gen5x8 | hacc-gpu-v80-(03\|04) |
| 3.2 | V80 | hacc-gpu-v80-(01\|02) |
| 3.2, 4.1, 4.2 | VCK5000 | hacc-gpu-u55c-01 |
| 3.3 | V80 | hacc-gpu-v80-(01\|02) |
| 3.5 | U55C | hacc-u55c-* |
| 3.5 | V80 (PCIe Gen5) | hacc-gpu-v80-(03\|04) |
| 3.4, 4.3 | - (build only) | any build server |

The systems above are configured with Ubuntu 22.04 running Linux 6.8.0 and hugepages enabled; though the configuration of nodes is subject to change over time. Additionally, all nodes include Vivado, CMake and gcc. The nodes for the energy efficiency comparison of Fig. 4 (U55C, V80 and GPUs) are listed in the README of `experiments/3.3_hbm/power_efficiency`.

Of the additional hardware, the AMD MI210 is available on the HACC (any of the hacc-gpu-* nodes), while the other devices (NVIDIA Jetson Thor, NVIDIA L4, NVIDIA BlueField-2) are not publicly available and are part of an internal cluster.

Coyote already includes a helper script, `coyote/util/program_hacc_local.sh`, which programs the FPGA with a bitstream and inserts the driver:
```bash
bash coyote/util/program_hacc_local.sh <path-to-bitstream> <path-to-driver-ko> [<device>]
```
`<path-to-bitstream>` is the `cyt_top.bit` (U55C) or `cyt_top.pdi` (V80, VCK5000) of the design, and `<device>` is the hdev device number of the FPGA (default: 1). A successful completion of the FPGA programming and driver insertion can be checked via a call to
```bash
sudo dmesg
```
If the driver insertion and bitstream programming went correctly through, the last printed message should be `probe returning 0`. If you see this, your system is all ready to run the experiment. Some experiments need additional steps (e.g., setting the PCIe slot to x8x8 for the bifurcated V80 in Section 3.1, or booting Linux on the Arm cores of the VCK5000 in Section 4.1); these are described in the experiment's README.

### Deploying on an independent set-up
The experiments can also be deployed on an independent system that meets the [requirements](#requirements) listed above.

The steps to follow when deploying an experiment on an independent set-up are:

0. Remove any stock FPGA drivers from AMI/XRT: `sudo rmmod ami` (V80 with AMI) or `sudo rmmod xocl` and `sudo rmmod xclmgmt` (U55C/VCK5000 with XRT). If the FPGA is already running Coyote, remove its driver: `sudo rmmod coyote_driver`.
1. Program the FPGA with the synthesized bitstream, using the Vivado Hardware Manager via the GUI or a custom script. The bitstream is `<build folder>/bitstreams/cyt_top.bit`; on Versal devices, the file extension is .pdi. An example TCL script to program the bitstream can be found [here](https://github.com/fpgasystems/hdev/blob/main/cli/program/flash_bitstream.tcl).
2. Rescan the PCIe devices (e.g., by removing the FPGA's PCIe device and rescanning the bus via `/sys/bus/pci`); this may require some tuning for your system. Alternatively, you can do a **warm** reboot of the system, which rescans PCIe but keeps the bitstream loaded.
3. Insert the driver using `sudo insmod coyote/driver/build/coyote_driver.ko`.

If the driver insertion and bitstream programming went correctly through, the last printed message in `sudo dmesg` should be `probe returning 0`. If you see this, your system is all ready to run the experiment.

## Common issues
Most problems with building or running Coyote are already covered in [Coyote's FAQ](https://fpgasystems.github.io/Coyote/intro/faq.html), so it is worth checking there first. Additional issues you may encounter specific to Versal devices are:

- **Networking on the V80 and the VCK5000 requires an IP licence.** The V80 uses the DCMAC and the VCK5000 uses the MRMAC, and both need an AMD licence. Without one, Vivado builds the design but refuses to write the device image (PDI), for example:
  ```
  ERROR: [Common 17-69] Command failed: This design contains one or more cells for which pdi generation is not permitted:
  inst_shell/inst_network_top/inst_network_module/cmac_wrapper_inst/inst_design_mrmac/mrmac/inst/i_design_mrmac_mrmac_0_top (design_mrmac_mrmac_0_mrmac_v3_0_0_top)
  ```
  After adding the licence, regenerate the IP (re-run `make project` and `make bitgen` in a clean build folder), since the existing netlist was generated without it.

- **The static checkpoints for the Versal devices require Vivado 2024.2 or newer.** By default, Coyote builds only the shell (services and applications) and links it against a prebuilt, routed and locked static layer (`coyote/hw/checkpoints/`). This saves build time and is what allows shells to be swapped at run time, but a checkpoint can only be opened by the Vivado version it was built with or a newer one. With an older Vivado, use the static build flow instead:
  ```bash
  cmake ../ -DFDEV_NAME=<v80|vck5000> -DBUILD_STATIC=1 -DBUILD_SHELL=0
  ```
  It synthesizes and implements the static layer (PCIe/DMA, CIPS, NoC and reconfiguration logic) from source together with the shell, as one design. It takes longer and produces a full device image, whose shell cannot be swapped with shells built against the prebuilt checkpoint.

- **V80 networking designs can spend hours in placement or report placement errors.** The DCMAC block design uses auto-pipelined AXI-Stream register slices (`rx_reg_slice` and `tx_reg_slice` in `coyote/hw/bd/versal/cr_dcmac.tcl`). In some builds, the placer spends several hours in the *Place Remaining* phase or reports `ERROR: [Place 30-8635] Failed to place some instances in placeRemaining` on these slices. If this happens, try a different Vivado version, or disable auto-pipelining and use a fixed number of register stages instead, e.g. two:
  ```tcl
  set_property -dict [list CONFIG.REG_CONFIG {15} CONFIG.NUM_SLR_CROSSINGS {0} CONFIG.PIPELINES_MASTER {2}] $rx_reg_slice
  ```
  and the same for `$tx_reg_slice`.

- **PetaLinux (Arm cores, Section 4.1) must match the Vivado release.** The Linux image for the Arm cores (`BUILD_LINUX=1`) is built with PetaLinux, which must be the same release as Vivado (e.g. PetaLinux 2025.2 with Vivado 2025.2). Source its `settings.sh` before running CMake; CMake checks the version and stops if they differ. Additionally:
  - `/bin/sh` must point to `bash` (on Ubuntu it points to `dash` by default; change it with `sudo dpkg-reconfigure dash`);
  - the build host must be one of the Linux distributions supported by that PetaLinux release (see AMD's PetaLinux reference guide, UG1144);
  - PetaLinux downloads its sources from AMD's mirrors, so the build host needs internet access;
  - the Linux build adds about 16 GB to the build folder.

## Long-term artifact availability
Once the artifact is made public, this repository, together with the Coyote branch `artefacts/asplos-2027`, will also be uploaded to [Zenodo](https://zenodo.org/). This repository and its Coyote branch `artefacts/asplos-2027` will remain frozen on GitHub, that is they will not change or receive new Coyote features and/or bug fixes, but instead remain stable to reproduce the exact results from the paper.

Users who want to use Coyote on the V80 or the VCK5000 should, in the future, primarily rely on the latest Coyote release and/or its [main branch (`master`)](https://github.com/fpgasystems/Coyote/tree/master), which will include support for the V80 and the VCK5000 and, in addition, receive bug fixes and new features, which the branch `artefacts/asplos-2027` will not.

## More information & FAQ
More information on Coyote can be found in its [examples](https://github.com/fpgasystems/Coyote/tree/master/examples), [documentation](https://fpgasystems.github.io/Coyote/) and [FAQ](https://fpgasystems.github.io/Coyote/intro/faq.html). Additionally, interested readers can refer to the [Coyote v2 paper](https://doi.org/10.1145/3731569.3764845) (SOSP '25) and the [ASPLOS 2025 tutorial](https://systems.ethz.ch/research/data-processing-on-modern-hardware/hacc/asplos25-tutorial-fpgas.html) on Coyote.

Any questions or issues regarding this artifact should either be directed to Benjamin Ramhorst via email (bramhorst@ethz.ch) or reported on GitHub as issues or discussions.

## Citation
If you use this artifact, please cite our paper. The BibTeX entry of the ASPLOS'27 paper will be added here once it is published.

## License
The artifact is released under the MIT license; see [LICENSE](LICENSE). Coyote and libstf are included as submodules, under their own (MIT) licenses.
