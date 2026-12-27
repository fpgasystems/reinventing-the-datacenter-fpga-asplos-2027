# 3.4 Frequency and timing closure (Table 3, Table 4)

This directory contains the hardware designs and scripts for the two timing-closure studies of Section 3.4, analyzing how the worst negative slack (WNS) of the same design changes (i) with the Vivado version and the effort level (Table 3) and (ii) when a functionally irrelevant 32-bit constant in the design is changed (Table 4). Unlike the other experiments, there is no software and no hardware to run; the results are presented in terms of the designs WNS, read from the timing report of the build.

## Table of contents
[Experiment overview](#experiment-overview)

[Folder structure](#folder-structure)

[Hardware synthesis](#hardware-synthesis)

[Parsing the results](#parsing-the-results)

[Additional information](#additional-information)

## Experiment overview
Each design is a Coyote shell with several copies of the same vFPGA. The number of vFPGAs and the clock are chosen such that timing closure is non-trivial. We use three representative apps: data movement (`perf_local`, adds a fixed value to every incoming word), encryption (`aes_encryption`, AES-128) and an RDMA benchmark (`perf_rdma`).

- Table 3 (`vivado_versions`): the three apps are synthesised, placed and routed on the U55C with a target frequency of 250 MHz, built with Vivado 2022.2, 2023.2, 2024.1, 2024.2, 2025.1 and 2025.2. High effort corresponds to the Coyote flag `BUILD_OPT=1` (`opt_design`, `place_design`, `phys_opt_design` and `route_design` with their more aggressive directives), while low effort uses the default directives and fewer vFPGAs.
- Table 4 (`design_randomness`): data movement and encryption on the U55C and the V80, 10 builds each, only differing in a 32-bit constant `RANDOM_VAR`. For data movement, the constant is added to every 64-bit lane of the stream; for encryption, it is XORed into the 128-bit key. Since nothing else changes, any difference in WNS comes from Vivado's PnR decisions and differences in the initial seed.

Table 4 was built with Vivado 2025.2; for Table 3, see the list above. The builds of the paper used 8 threads (Vivado's default limit). For bit-exact results, the Vivado version, the patch level and the number of threads have to match.

The designs are configured as follows; all parameters are set in the respective `hw/CMakeLists.txt`:

| Table | Board | App (`TARGET_APP`) | vFPGAs (`N_REGIONS`) | Clocks (`SCLK_F`/`ACLK_F`) | CMake parameters |
|---|---|---|---|---|---|
| 3 | Alveo U55C | `perf_local` | 3 (high effort), 1 (low effort) | 250/250 MHz (default) | `-DFDEV_NAME=u55c -DTARGET_APP=perf_local` |
| 3 | Alveo U55C | `aes_encryption` | 8 (high effort), 6 (low effort) | 250/250 MHz (default) | `-DFDEV_NAME=u55c -DTARGET_APP=aes_encryption` |
| 3 | Alveo U55C | `perf_rdma` | 3 (high effort), 1 (low effort) | 250/250 MHz (default) | `-DFDEV_NAME=u55c -DTARGET_APP=perf_rdma` |
| 4 | Alveo U55C | `perf_local` | 3 | 250/250 MHz | `-DFDEV_NAME=u55c -DTARGET_APP=perf_local -DRANDOM_VAR=<value>` |
| 4 | Alveo U55C | `aes_encryption` | 6 | 250/250 MHz (default) | `-DFDEV_NAME=u55c -DTARGET_APP=aes_encryption -DRANDOM_VAR=<value>` |
| 4 | Alveo V80 | `perf_local` | 2 | 350/350 MHz | `-DFDEV_NAME=v80 -DTARGET_APP=perf_local -DRANDOM_VAR=<value>` |
| 4 | Alveo V80 | `aes_encryption` | 7 | 280/280 MHz | `-DFDEV_NAME=v80 -DTARGET_APP=aes_encryption -DRANDOM_VAR=<value>` |

## Folder structure
```
3.4_frequency/
├── vivado_versions/hw/     # Table 3
│   ├── high_effort/        # CMakeLists.txt (BUILD_OPT=1)
│   ├── low_effort/         # CMakeLists.txt
│   └── apps/               # perf_local, aes_encryption, perf_rdma
├── design_randomness/      # Table 4
│   ├── hw/                 # CMakeLists.txt, apps/{perf_local,aes_encryption}
│   ├── seeds_paper.csv     # the RANDOM_VAR of every paper build
│   └── scripts/generate_seeds.py
├── scripts/
│   ├── build_vivado_versions.py    # runs the Table 3 builds, several at a time
│   ├── build_design_randomness.py  # draws RANDOM_VAR values and runs the Table 4 builds
│   ├── parse_timing.py             # finished builds -> CSV with the WNS
│   └── setup_exact_coyote.sh       # Coyote at the commits of the paper builds
├── paper_coyote/           # created by setup_exact_coyote.sh, not in git
└── results/paper-src/      # the data behind the paper
    ├── vivado_versions.csv, design_randomness.csv
    └── timing-reports/     # shell_timing_summary.rpt of every paper build
```

## Hardware synthesis
All builds follow Coyote's default CMake flow and require Vivado. Table 3 needs Vivado 2022.2, 2023.2, 2024.1, 2024.2, 2025.1 and 2025.2; Table 4 was built with Vivado 2025.2. In general, hardware builds take hours, so it's recommended to use `screen` or `tmux`, to make sure the build survives a lost connection. The parser takes device, app and tag from the name of the build folder, `build_<device>_<app>_<tag>`, so name them as below. In the following, `<3.4_frequency>` is the path to this folder.

### Coyote version
The builds can either use the version of Coyote in this artifact (the `coyote/` submodule), or the exact Coyote commits we used for the paper, at the time of the benchmarks. These commits are outdated by now, but they can be used to re-create the exact numbers of the paper. Since the benchmarks, Coyote's hardware has changed, and as shown, even the slight changes in the netlist affect the WNS. Therefore, please choose between using the previous version of Coyote we used for our experiments to exactly reproduce the numbers, or, to analyze general trends in timing closure with Vivado versions and/or randonmness, use the new version which should produce similar results. To use the exact version from the paper, check it out by running the following from the root of the artifact:
```bash
bash experiments/3.4_frequency/scripts/setup_exact_coyote.sh
```
This creates `paper_coyote/vivado_versions` (commit `33efd41f`, used for Table 3) and `paper_coyote/design_randomness` (commit `b9f18263`, used for Table 4), two checkouts of the `coyote/` repository. For both tables, the Coyote in this artifact is the default, and `-DPAPER_EXACT=1` selects the paper's commit.

### Table 3
Every app is built once per effort level and Vivado version, where `<version>` is one of 2022.2, 2023.2, 2024.1, 2024.2, 2025.1 and 2025.2 (it is also the tag of the build folder). To re-create the exact numbers of the paper, add `-DPAPER_EXACT=1` to the cmake calls:
```bash
source <path-to-vivado-<version>>/settings64.sh

# High effort, data movement
cd <3.4_frequency>/vivado_versions/hw/high_effort
mkdir -p builds/build_u55c_perf_local_<version> && cd builds/build_u55c_perf_local_<version>
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=perf_local
make project && make bitgen

# High effort, encryption
cd <3.4_frequency>/vivado_versions/hw/high_effort
mkdir -p builds/build_u55c_aes_encryption_<version> && cd builds/build_u55c_aes_encryption_<version>
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=aes_encryption
make project && make bitgen

# High effort, RDMA
cd <3.4_frequency>/vivado_versions/hw/high_effort
mkdir -p builds/build_u55c_perf_rdma_<version> && cd builds/build_u55c_perf_rdma_<version>
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=perf_rdma
make project && make bitgen

# Low effort, data movement
cd <3.4_frequency>/vivado_versions/hw/low_effort
mkdir -p builds/build_u55c_perf_local_<version> && cd builds/build_u55c_perf_local_<version>
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=perf_local
make project && make bitgen

# Low effort, encryption
cd <3.4_frequency>/vivado_versions/hw/low_effort
mkdir -p builds/build_u55c_aes_encryption_<version> && cd builds/build_u55c_aes_encryption_<version>
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=aes_encryption
make project && make bitgen

# Low effort, RDMA
cd <3.4_frequency>/vivado_versions/hw/low_effort
mkdir -p builds/build_u55c_perf_rdma_<version> && cd builds/build_u55c_perf_rdma_<version>
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=perf_rdma
make project && make bitgen
```

Since running 36 builds by hand is tedious, `scripts/build_vivado_versions.py` automates them. It takes a list of apps (`-a`), effort levels (`-e`) and Vivado versions (`-v`); an omitted option means all of its values. For every combination, it runs `cmake`, `make project` and `make bitgen` in the build folder from above, with the matching Vivado version, `-j` builds at the same time. Each build folder gets the logs and a `status.txt`, and the script prints a summary once all builds have finished. From this folder:
```bash
python3 scripts/build_vivado_versions.py -j 8                                           # all 36 builds, 8 at a time
python3 scripts/build_vivado_versions.py -j 2 -a perf_local -e high -v 2024.2 2025.2    # 2 builds
```
`--paper-exact` builds on the paper's Coyote, and the Vivado versions are sourced from `--xilinx-dir` (default `/tools/Xilinx`). An existing build folder is not overwritten, unless `--clean` is passed. Each build needs a lot of memory, so choose `-j` according to the RAM of the machine.

### Table 4
One build per (device, app, run). The value of `RANDOM_VAR` of every build of the paper is in `design_randomness/seeds_paper.csv` (columns `device, app, run, random_var`). For the first run:
```bash
source <path-to-vivado>/settings64.sh

# U55C, data movement, run 1
cd <3.4_frequency>/design_randomness/hw
mkdir -p builds/build_u55c_perf_local_run1 && cd builds/build_u55c_perf_local_run1
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=perf_local -DRANDOM_VAR=1633724538
make project && make bitgen

# U55C, encryption, run 1
cd <3.4_frequency>/design_randomness/hw
mkdir -p builds/build_u55c_aes_encryption_run1 && cd builds/build_u55c_aes_encryption_run1
cmake ../../ -DFDEV_NAME=u55c -DTARGET_APP=aes_encryption -DRANDOM_VAR=516635942
make project && make bitgen

# V80, data movement, run 1
cd <3.4_frequency>/design_randomness/hw
mkdir -p builds/build_v80_perf_local_run1 && cd builds/build_v80_perf_local_run1
cmake ../../ -DFDEV_NAME=v80 -DTARGET_APP=perf_local -DRANDOM_VAR=1482290464
make project && make bitgen

# V80, encryption, run 1
cd <3.4_frequency>/design_randomness/hw
mkdir -p builds/build_v80_aes_encryption_run1 && cd builds/build_v80_aes_encryption_run1
cmake ../../ -DFDEV_NAME=v80 -DTARGET_APP=aes_encryption -DRANDOM_VAR=492491202
make project && make bitgen
```
For runs 2 to 10, only the run in the folder name and `RANDOM_VAR` change, as listed in `seeds_paper.csv`.

By default, this builds on the Coyote in this artifact. To re-create the exact numbers of the paper, run `setup_exact_coyote.sh` (see [Coyote version](#coyote-version)) and add `-DPAPER_EXACT=1` to the cmake call.

To run the study with new constants, `scripts/build_design_randomness.py` draws `-n` random values of `RANDOM_VAR` (between 1 and 2^32-1; 0 is the baseline) and builds one app (`-a`) with each of them, on the selected devices (`-d`, default: both), `-j` builds at the same time. The effort (`-e`, `high` or `low`) defaults to that of the paper builds of the app: high for data movement, low for encryption. The values are written to `design_randomness/hw/builds/seeds_<app>_<date>.csv`, and the builds go to `design_randomness/hw/builds/build_<device>_<app>_<effort>-<value>`. From this folder:
```bash
python3 scripts/build_design_randomness.py -a perf_local -n 10 -j 5                     # 10 values, U55C and V80: 20 builds
python3 scripts/build_design_randomness.py -a aes_encryption -e high -n 4 -d v80 -j 4    # 4 values, V80 only, high effort
```
`--rng-seed` makes the values reproducible, `-v` selects the Vivado version (default 2025.2) and `--paper-exact` builds on the paper's Coyote; `--xilinx-dir` and `--clean` work as for Table 3. The effort can also be set by hand, with `-DEFFORT=<high|low>` in the cmake call.

## Parsing the results
`scripts/parse_timing.py` goes through the given folders, finds all `build_<device>_<app>_<tag>` builds with a `reports/shell_timing_summary.rpt` and prints one CSV row per build to stdout. Builds that are still running or failed are listed on stderr. 
```bash
python3 scripts/parse_timing.py vivado_versions/hw/high_effort/builds vivado_versions/hw/low_effort/builds > results/vivado_versions.csv
python3 scripts/parse_timing.py design_randomness/hw/builds > results/design_randomness.csv
```
The columns are `build, device, app, effort, vivado_version, n_regions, sclk_MHz, aclk_MHz, random_var, wns_ns`, i.e., Table 3 (`random_var` empty) and Table 4 (one row per run) are the rows of the respective CSVs.

To get the same CSVs from the data behind the paper, the script re-reads the timing reports in `results/paper-src/timing-reports/`:
```bash
python3 scripts/parse_timing.py --paper vivado_versions      # Table 3
python3 scripts/parse_timing.py --paper design_randomness    # Table 4
```
Both print the same rows as `results/paper-src/vivado_versions.csv` and `results/paper-src/design_randomness.csv`.
