/**
 * This file is part of Coyote <https://github.com/fpgasystems/Coyote>
 *
 * MIT Licence
 * Copyright (c) 2026, Systems Group, ETH Zurich
 * All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/**
 * HBM read benchmark — FPGA-driven stride sweep.
 *
 * Allocates a large HBM buffer, then for each (req_size, stride) combination
 * arms the vFPGA to issue n_reps LOCAL_READ requests and polls the on-chip
 * timer for true end-to-end HBM throughput — no software-loop overhead.
 */

#include <iostream>
#include <fstream>
#include <filesystem>
#include <vector>
#include <numeric>
#include <cmath>
#include <cstring>
#include <stdexcept>

#include <boost/program_options.hpp>
#include <coyote/cThread.hpp>

namespace po = boost::program_options;
using namespace coyote;

static constexpr uint64_t AXI_BEAT_BYTES = 64;

// Configuration of the hardware (hw/CMakeLists.txt); the vFPGA timer runs on ACLK
#define ACLK_MHZ 200

// ── Register map — must match perf_fpga_axi_ctrl_parser.sv ───────────────────
enum Reg : uint32_t {
    CTRL_REG     = 0,
    DONE_REG     = 1,
    TIMER_REG    = 2,
    VADDR_REG    = 3,
    STRIDE_REG   = 4,
    PID_REG      = 5,
    N_REPS_REG   = 6,
    N_BEATS_REG  = 7,
    REQ_SIZE_REG = 8,
};

static std::pair<double, double> mean_std(const std::vector<double>& v) {
    double m = std::accumulate(v.begin(), v.end(), 0.0) / v.size();
    double sq = 0.0;
    for (double x : v) sq += (x - m) * (x - m);
    return {m, std::sqrt(sq / v.size())};
}

// Run the FPGA benchmark for one (req_size, stride, n_reps) configuration.
// Returns the measured number of clock cycles.
static uint64_t run_one(cThread& ct, void* mem, uint64_t req_size, uint64_t stride,
                        uint64_t n_reps)
{
    uint64_t n_beats = n_reps * (req_size / AXI_BEAT_BYTES);

    ct.setCSR(reinterpret_cast<uint64_t>(mem), VADDR_REG);
    ct.setCSR(stride,   STRIDE_REG);
    ct.setCSR(ct.getCtid(), PID_REG);
    ct.setCSR(n_reps,   N_REPS_REG);
    ct.setCSR(n_beats,  N_BEATS_REG);
    ct.setCSR(req_size, REQ_SIZE_REG);

    // Start
    ct.setCSR(0x1, CTRL_REG);

    // Poll until done
    while (ct.getCSR(DONE_REG) == 0) {}

    return ct.getCSR(TIMER_REG);
}

// ── Main ──────────────────────────────────────────────────────────────────────

int main(int argc, char* argv[]) {
    unsigned int n_runs, n_warmups, buf_size_mib;
    std::string addr_map, out_dir;

    po::options_description opts("HBM read benchmark options");
    opts.add_options()
        ("map",           po::value<std::string>(&addr_map)->required(),
                          "HBM_ADDR_MAP of the bitstream: coyote_block (Map A) or row_bank_column_bgo (Map B) (CSV label)")
        ("runs,r",        po::value<unsigned int>(&n_runs)->default_value(50),
                          "Timed runs per configuration")
        ("warmups,w",     po::value<unsigned int>(&n_warmups)->default_value(10),
                          "Warm-up runs (not timed)")
        ("buf-size-mib,b", po::value<unsigned int>(&buf_size_mib)->default_value(128),
                          "HBM buffer size in MiB (max ~255 on V80 block-mem)")
        ("out",           po::value<std::string>(&out_dir)->default_value("."),
                          "Output directory of the CSV");

    po::variables_map vm;
    try {
        po::store(po::parse_command_line(argc, argv, opts), vm);
        po::notify(vm);
        if (addr_map != "coyote_block" && addr_map != "row_bank_column_bgo")
            throw po::error("unknown map " + addr_map);
    } catch (const po::error& e) {
        std::cerr << "Error: " << e.what() << "\n\n" << opts << "\n";
        return EXIT_FAILURE;
    }

    const uint64_t BUF_BYTES = static_cast<uint64_t>(buf_size_mib) * 1024 * 1024;

    // ── Sweep parameters ──────────────────────────────────────────────────────
    // req_size: individual HBM request size in bytes
    const std::vector<uint64_t> REQ_SIZES = {256, 512, 1024, 2048};

    // stride: 0 → use stride=req_size (sequential/contiguous)
    const std::vector<std::pair<std::string, uint64_t>> STRIDES = {
        {"sequential",    0},
        {"stride_4k",     4096},
        {"stride_8k",     8192},
        {"stride_16k",    16384},
        {"stride_32k",    32768},
        {"stride_64k",    65536},
        {"stride_128k",   131072},
    };

    // n_reps = TARGET / req_size must be >> N_OUTSTANDING (64) for all req_sizes.
    const uint64_t TARGET_TOTAL_BYTES = 16 * 1024 * 1024;

    // ── Setup ─────────────────────────────────────────────────────────────────
    cThread ct(0, getpid());

    std::cout << "Allocating " << buf_size_mib << " MiB from HBM block 0 ...\n";
    void* mem = ct.getMem({.alloc = CoyoteAllocType::HPF,
                           .size  = BUF_BYTES,
                           .mem_block = 0});
    if (!mem) throw std::runtime_error("HBM allocation failed");

    std::memset(mem, 0xAB, BUF_BYTES);

    std::cout << "Offloading buffer to HBM ...\n";
    syncSg sg = {.addr = mem, .len = BUF_BYTES};
    ct.invoke(CoyoteOper::LOCAL_OFFLOAD, sg);
    std::cout << "Ready.\n\n";

    // ── CSV setup ─────────────────────────────────────────────────────────────
    std::filesystem::create_directories(out_dir);
    const std::string csv_path = out_dir + "/stride_" + addr_map + ".csv";
    std::ofstream csv(csv_path);
    if (!csv) throw std::runtime_error("Cannot open " + csv_path);
    csv << "board,hbm_impl,hbm_addr_map,clock_MHz,req_size_B,stride_label,stride_B,n_reps,total_B,n_runs,"
           "throughput_mean_GiBps,throughput_std_GiBps\n";

    // ── Sweep ─────────────────────────────────────────────────────────────────
    for (auto req_size : REQ_SIZES) {
        for (auto& [label, stride_raw] : STRIDES) {
            uint64_t stride = (stride_raw == 0) ? req_size : stride_raw;

            // Compute n_reps: enough to hit TARGET_TOTAL_BYTES but fit in buffer
            uint64_t n_reps = TARGET_TOTAL_BYTES / req_size;
            uint64_t window = (n_reps - 1) * stride + req_size;
            if (window > BUF_BYTES)
                n_reps = (BUF_BYTES - req_size) / stride + 1;

            uint64_t total_bytes = n_reps * req_size;

            std::vector<double> tput_gib;
            for (unsigned int r = 0; r < n_warmups + n_runs; r++) {
                double t_s = run_one(ct, mem, req_size, stride, n_reps) / (ACLK_MHZ * 1e6);
                if (r >= n_warmups)
                    tput_gib.push_back(total_bytes / t_s / (1 << 30));
            }
            auto [tput_mean, tput_std] = mean_std(tput_gib);

            csv << "v80,block," << addr_map << "," << ACLK_MHZ << "," << req_size << "," << label << "," << stride << ","
                << n_reps << "," << total_bytes << "," << n_runs << "," << tput_mean << "," << tput_std << "\n";
            std::cout << "req = " << req_size << " B, " << label << ": " << tput_mean << " +/- " << tput_std << " GiB/s\n";
        }
    }

    std::cout << "Results written to " << csv_path << "\n";
    return EXIT_SUCCESS;
}
