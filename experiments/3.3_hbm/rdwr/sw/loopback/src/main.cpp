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

#include <cstdlib>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <numeric>
#include <cmath>

#include <boost/program_options.hpp>
#include <coyote/cThread.hpp>
#include <coyote/cBench.hpp>

// Transfers queued per timed run — amortises per-invocation overhead
#define N_REPS 1

// Fixed transfer size
#define TRANSFER_SIZE (32 * 1024 * 1024)

// Configuration of the hardware (hw/loopback/CMakeLists.txt)
#define ACLK_MHZ 200

namespace po = boost::program_options;
using namespace coyote;

static std::pair<double, double> mean_std(const std::vector<double>& v) {
    double m = std::accumulate(v.begin(), v.end(), 0.0) / v.size();
    double sq = 0.0;
    for (double x : v) sq += (x - m) * (x - m);
    return {m, std::sqrt(sq / v.size())};
}

int main(int argc, char* argv[]) {
    std::string mode, out_dir;
    unsigned int runs;

    po::options_description opts("Coyote HBM Concurrent Read+Write Benchmark");
    opts.add_options()
        ("mode,m",
         po::value<std::string>(&mode)->required(),
         "rdwr (EN_MEM_STRIPE=0 bitstream), rdwr_stripe (EN_MEM_STRIPE=1 bitstream) or rdwr_distinct_pc (EN_MEM_STRIPE=0 bitstream)")
        ("runs,r",
         po::value<unsigned int>(&runs)->default_value(50),
         "Number of timed repetitions")
        ("out",
         po::value<std::string>(&out_dir)->default_value("."),
         "Output directory of the CSV");

    po::variables_map vm;
    try {
        po::store(po::parse_command_line(argc, argv, opts), vm);
        po::notify(vm);
        if (mode != "rdwr" && mode != "rdwr_stripe" && mode != "rdwr_distinct_pc")
            throw po::error("unknown mode " + mode);
    } catch (const po::error& e) {
        std::cerr << "Error: " << e.what() << "\n\n" << opts << "\n";
        return EXIT_FAILURE;
    }

    // ── Allocate HBM-backed hugepage memory ───────────────────────────────────
    // With one vFPGA and N_CARD_AXI=1, mem_block=0 maps to HBM port 31 (PC 15), while mem_block=-1 takes
    // the first port with free memory (port 0, PC 0); rdwr_distinct_pc places the destination there.

    cThread cth(0, getpid());

    int* src_mem = (int*) cth.getMem({.alloc = CoyoteAllocType::HPF,
                                       .size  = TRANSFER_SIZE,
                                       .mem_block = 0});
    int* dst_mem = (int*) cth.getMem({.alloc = CoyoteAllocType::HPF,
                                       .size  = TRANSFER_SIZE,
                                       .mem_block = mode == "rdwr_distinct_pc" ? -1 : 0});

    if (!src_mem || !dst_mem)
        throw std::runtime_error("Hugepage allocation failed");

    // Fill source with known pattern; zero destination
    const size_t n_ints = TRANSFER_SIZE / sizeof(int);
    for (size_t i = 0; i < n_ints; i++) {
        src_mem[i] = rand() % 1024 - 512;
        dst_mem[i] = 0;
    }

    // Pin pages and pre-load HBM before timing
    cth.invoke(CoyoteOper::LOCAL_OFFLOAD, syncSg{.addr = src_mem, .len = TRANSFER_SIZE});
    cth.invoke(CoyoteOper::LOCAL_OFFLOAD, syncSg{.addr = dst_mem, .len = TRANSFER_SIZE});

    // ── Scatter-gather descriptors ────────────────────────────────────────────

    localSg src_sg = {.addr = src_mem, .len = TRANSFER_SIZE, .stream = STRM_CARD};
    localSg dst_sg = {.addr = dst_mem, .len = TRANSFER_SIZE, .stream = STRM_CARD};

    // ── Benchmark ─────────────────────────────────────────────────────────────

    cBench bench(runs, /*n_warmups=*/10);

    auto prep_fn = [&]() { cth.clearCompleted(); };

    auto bench_fn = [&]() {
        for (int i = 0; i < N_REPS; i++)
            cth.invoke(CoyoteOper::LOCAL_TRANSFER, src_sg, dst_sg);

        while (cth.checkCompleted(CoyoteOper::LOCAL_TRANSFER) != N_REPS) {}
    };

    bench.execute(bench_fn, prep_fn);

    // ── Correctness check ─────────────────────────────────────────────────────
    // Sync the HBM-resident destination back to host memory to verify the
    // kernel incremented every element by 1 (perf_local behaviour).

    cth.invoke(CoyoteOper::LOCAL_SYNC, syncSg{.addr = dst_mem, .len = TRANSFER_SIZE});

    for (size_t i = 0; i < n_ints; i++) {
        if (dst_mem[i] != src_mem[i] + 1)
            throw std::runtime_error(
                "Correctness check failed at index " + std::to_string(i)
                + " (expected " + std::to_string(src_mem[i] + 1)
                + ", got "      + std::to_string(dst_mem[i]) + ")");
    }
    std::cout << "Correctness check passed.\n\n";

    // ── Statistics ────────────────────────────────────────────────────────────
    // LOCAL_TRANSFER moves TRANSFER_SIZE bytes from HBM (read) and the same
    // number of bytes back to HBM (write) in each invocation; the throughput is
    // one-way (N_REPS * TRANSFER_SIZE / t), the aggregate HBM traffic is twice that.

    std::vector<double> tput_gib;
    for (double t_ns : bench.getAll())
        tput_gib.push_back((double) N_REPS * TRANSFER_SIZE / (t_ns * 1e-9) / (1 << 30));
    auto [tput_mean, tput_std] = mean_std(tput_gib);

    std::cout << "  throughput  : " << tput_mean << " +/- " << tput_std << " GiB/s\n";

    // ── Write CSV ─────────────────────────────────────────────────────────────

    std::filesystem::create_directories(out_dir);
    std::string csv_path = out_dir + "/hbm_" + mode + ".csv";
    std::ofstream csv(csv_path);
    if (!csv) throw std::runtime_error("Cannot open " + csv_path);
    csv << "board,hbm_impl,clock_MHz,mode,size_B,n_reps,n_runs,throughput_mean_GiBps,throughput_std_GiBps\n";
    csv << "v80,unified," << ACLK_MHZ << "," << mode << "," << TRANSFER_SIZE << "," << N_REPS << "," << runs << ","
        << tput_mean << "," << tput_std << "\n";

    std::cout << "Results written to " << csv_path << "\n";
    return EXIT_SUCCESS;
}
