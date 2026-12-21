# 3.4 Frequency: timing closure (Tables 3 and 4)

> DRAFT written by the implementing agent; the human finalises this README.

Timing closure (WNS of the routed shell) of multi-vFPGA designs:
- **Table 3:** the same design across Vivado versions, high and low effort (U55C, 250 MHz).
- **Table 4:** the same design with a functionally irrelevant 32-bit constant changed (design randomness), U55C and V80.

## Vivado versions
| Table | Vivado (build) |
|---|---|
| 3 | 2022.2 (3671981), 2023.2 (4029153), 2024.1 (5076996), 2024.2 (5239630), 2025.1 (6140274), 2025.2 (6299465) |
| 4 | 2025.2 (6299465) |
| `random/` | 2025.2 (default of `artefacts/asplos-2027`) |

The versions come from the build reports (`vivado_version` column of the CSVs). All paper builds placed and routed with 8 threads (Vivado's default limit). Bit-exact results need the same Vivado version and patch level and the same thread count.

## Layout
- `exact/`: bit-exact reproduction of the paper builds, on the legacy Coyote state that produced them (branch `dev/paper-freq-exact` of the `coyote/` submodule).
  - `vivado_versions/hw/{high_effort,low_effort}`: Table 3 (apps `perf_local` = data movement, `aes_encryption` = encryption, `perf_rdma` = RDMA).
  - `design_randomness/hw`: Table 4; the paper's constants are in `design_randomness/seeds_paper.csv` (`-DRANDOM_VAR=<value>`).
  - `scripts/setup_exact_coyote.sh`: creates `exact/coyote`, the Coyote worktree that the `exact/` CMake projects use by default.
- `random/`: the Table 4 study on the current Coyote (`artefacts/asplos-2027`), with fresh constants (`-DRANDOM_FREQ_VAR=<value>`, 0 = baseline). Configurations and Vivado directives match the paper builds.
- `scripts/`: `parse_timing.py` (builds → CSV), `table_vivado_versions.py` (Table 3), `table_design_randomness.py` (Table 4).
- `results/paper-src/`: `vivado_versions.csv` (Table 3) and `design_randomness.csv` (Table 4), one row per paper build, written by `parse_timing.py` from the original build folders. The per-build reports and `base.tcl` files are kept outside the repository.

## Reproducing the tables from the paper data
```bash
python3 scripts/table_vivado_versions.py results/paper-src/vivado_versions.csv
python3 scripts/table_design_randomness.py results/paper-src/design_randomness.csv
```
Both print the paper's LaTeX `tabular`. The CSVs also hold the ML-predicted placer directive of each U55C high-effort build.

## Rebuilding
Builds take hours; run each in its own `screen`. The parser takes the app from the build folder name, `build_<device>_<app>_<tag>`.

### exact/
```bash
bash exact/scripts/setup_exact_coyote.sh        # once
# Table 3: one build per (effort, app, Vivado version), U55C only
source <Vivado <version> install>/settings64.sh
cd exact/vivado_versions/hw/high_effort         # or low_effort
mkdir -p builds/build_u55c_perf_local_<version> && cd $_
cmake ../.. -DFDEV_NAME=u55c -DTARGET_APP=perf_local   # perf_local | aes_encryption | perf_rdma
make project && make bitgen
# Table 4: one build per (device, app, run) of seeds_paper.csv, Vivado 2025.2
cd exact/design_randomness/hw
mkdir -p builds/build_u55c_perf_local_run1 && cd $_
cmake ../.. -DFDEV_NAME=u55c -DTARGET_APP=perf_local -DRANDOM_VAR=1633724538
make project && make bitgen
```
Then: `python3 scripts/parse_timing.py exact/vivado_versions/hw > results/vivado_versions.csv` (same for `exact/design_randomness/hw`), and pipe the CSV into the table script.

### random/
```bash
python3 random/scripts/generate_seeds.py -n 10 --out-dir random/results   # seeds_<date>.csv
cd random/hw
mkdir -p builds/build_v80_aes_encryption_run1 && cd $_
cmake ../.. -DFDEV_NAME=v80 -DTARGET_APP=aes_encryption -DRANDOM_FREQ_VAR=<value>
make project && make bitgen
# from experiments/3.4_frequency, once the builds are done
python3 scripts/parse_timing.py random/hw > random/results/timing.csv
python3 scripts/table_design_randomness.py random/results/timing.csv
```

## Methodology notes
- **Near-edge tuning** (TODO(human): confirm): the number of vFPGAs and the clocks were chosen so that each design sits close to the timing edge; far from the edge, perturbations do not change the outcome.
- **Flat build:** `BUILD_STATIC=1`, `BUILD_SHELL=0`, `EN_SHELL_PBLOCK=0`: the static layer is rebuilt without the shell floorplan, so the whole design is placed together.
- **ILAs:** `exact/` and `random/` keep them as in the paper builds (the V80 data-movement build has none: `EN_MEM=0` compiles it out). `random/` apps match the paper's except for the `RANDOM_VAR` → `RANDOM_FREQ_VAR` rename.
- **High effort** (`BUILD_OPT=1`): `opt_design Explore`; `place_design Auto_1` on the U55C (ML-predicted directive in the CSV), `AggressiveExplore` with timing subdirectives on the V80; `phys_opt_design`/`route_design`/post-route `phys_opt_design` `AggressiveExplore`.
- **Low effort** (`BUILD_OPT=0`): default directives, plus a post-route `phys_opt_design` (see deviations), fewer vFPGAs.
- **Perturbation:** data movement adds the constant to every 64-bit lane; encryption XORs it into the 128-bit key. Table 4 statistics: passing = WNS ≥ 0; sample standard deviation over all runs; worst WNS.
- **RDMA on Vivado 2025.2** does not reach implementation: IP customisation of the CMAC fails (`GT_GROUP_SELECT` out of range), hence "--" in Table 3.

## Known deviations of the paper builds
- Table 4, U55C encryption: runs 1, 2, 3 and 5 ran without a post-route `phys_opt_design`; runs 4 and 6–10 with one (run 4's in a later, separate session on the routed checkpoint). `random/` uses the post-route step for all low-effort builds.
- Table 4, U55C data movement used an earlier `vfpga_top.svh` without the `` `ifdef EN_MEM `` guards. It is functionally identical on the U55C (`EN_MEM=1`), but bit-exactness of these 10 builds with the shipped file is not verified.
- Table 4, V80 data movement: the 10 seeds gave only 5 distinct implementations (runs 2, 3, 4, 5, 8 and runs 6, 7 have identical timing reports). The identical runs share their number of trailing zero bits (run 10 shares runs 6/7's but differs slightly); with the ILA compiled out, the constant adder is the only perturbation, and its netlist seems to depend mainly on the low zero bits. `random/` V80 data-movement builds can repeat in the same way.
- Table 3: `build_u55c_aes_encryption_2024.2` (high effort) was rebuilt in June 2026 from a different checkout than the other Table 3 builds.

## Cost
Table 3: 36 builds, 153 h sequential for the 34 that completed (first session start to report, from the logs), ~45 GB. Table 4: 40 builds, ~50 GB; TODO(human): per-build time (the logs include restarts).
