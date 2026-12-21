/**
 * This file is part of the Coyote <https://github.com/fpgasystems/Coyote>
 *
 * MIT Licence
 * Copyright (c) 2021-2026, Systems Group, ETH Zurich
 * All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:

 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.

 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numeric>

// External library for easier parsing of CLI arguments by the executable
#include <boost/program_options.hpp>

// Coyote-specific includes
#include <coyote/cBench.hpp>
#include <coyote/cThread.hpp>

// Constants
#define N_THROUGHPUT_REPS 32
#define N_RUNS 50
#define N_WARMUPS 10

// Transfer sizes: 64 B to 4 MiB, doubling
#define MIN_SIZE 64
#define MAX_SIZE (4 * 1024 * 1024)

// The destination buffer starts 32 KiB (8 Ki integers) after its allocation
#define DST_OFFSET (8 * 1024)

// Default vFPGA to assign cThreads to; for designs with one region (vFPGA) this is the only possible value
#define DEFAULT_VFPGA_ID 0

// Returns the time [ns] of each timed run
std::vector<double> run_bench(
    coyote::cThread &coyote_thread, coyote::localSg &src_sg, coyote::localSg &dst_sg,
    int *src_mem, int *dst_mem, uint transfers
) {
    // Initialise helper benchmarking class
    coyote::cBench bench(N_RUNS, N_WARMUPS);

    // Randomly set the source data between -512 and +512; initialise destination memory to 0
    for (unsigned int i = 0; i < src_sg.len / sizeof(int); i++) {
        src_mem[i] = rand() % 1024 - 512;
        dst_mem[i] = 0;
    }

    // Function called before every iteration of the benchmark, can be used to clear previous flags, states etc.
    auto prep_fn = [&]() {
        coyote_thread.clearCompleted();
    };

    // Execute benchmark
    auto bench_fn = [&]() {
        for (uint i = 0; i < transfers; i++) {
            coyote_thread.invoke(coyote::CoyoteOper::LOCAL_TRANSFER, src_sg, dst_sg);
        }
        while (coyote_thread.checkCompleted(coyote::CoyoteOper::LOCAL_TRANSFER) != transfers) {}
    };

    bench.execute(bench_fn, prep_fn);

    // Sync data back from the card
    coyote::syncSg sg_sync;
    sg_sync = {.addr = src_mem, .len = src_sg.len };
    coyote_thread.invoke(coyote::CoyoteOper::LOCAL_SYNC, sg_sync);

    sg_sync = {.addr = dst_mem, .len = dst_sg.len };
    coyote_thread.invoke(coyote::CoyoteOper::LOCAL_SYNC, sg_sync);

    // Make sure destination matches the source + 1 (the vFPGA logic in perf_local adds 1 to every 32-bit element, i.e. integer)
    for (unsigned int i = 0; i < src_sg.len / sizeof(int); i++) {
        if ((src_mem[i] + 1) != dst_mem[i]) {
            throw std::runtime_error("Wrong result!");
        }
    }

    return bench.getAll();
}

std::pair<double, double> mean_std(const std::vector<double> &v) {
    double m = std::accumulate(v.begin(), v.end(), 0.0) / v.size();
    double var = 0.0;
    for (double x : v) var += (x - m) * (x - m);
    return {m, std::sqrt(var / v.size())};
}

int main(int argc, char *argv[])  {
    std::string board, out_dir;

    boost::program_options::options_description runtime_options("Host-initiated card loopback throughput: V80 DDR => vFPGA => V80 DDR");
    runtime_options.add_options()
        ("board", boost::program_options::value<std::string>(&board)->default_value("v80"), "Board of the bitstream (CSV label)")
        ("out", boost::program_options::value<std::string>(&out_dir)->default_value("."), "Output directory of throughput.csv (rows are appended)");
    boost::program_options::variables_map command_line_arguments;
    boost::program_options::store(boost::program_options::parse_command_line(argc, argv, runtime_options), command_line_arguments);
    boost::program_options::notify(command_line_arguments);

    // Obtain a Coyote thread
    coyote::cThread coyote_thread(DEFAULT_VFPGA_ID, getpid());

    // Allocate memory for source and destination data
    int *src_mem = (int *) coyote_thread.getMem({coyote::CoyoteAllocType::HPF, MAX_SIZE});
    int *dst_alloc = (int *) coyote_thread.getMem({coyote::CoyoteAllocType::HPF, MAX_SIZE + 2 * 1024 * 1024});
    if (!src_mem || !dst_alloc) {
        std::cerr << "Could not allocate memory; exiting..." << std::endl;
        return EXIT_FAILURE;
    }
    int *dst_mem = dst_alloc + DST_OFFSET;

    // Card memory (DDR) requires multiple AXI to achieve full bandwidth: read on stream 0, write on stream 1
    coyote::localSg src_sg = { .addr = src_mem, .stream = coyote::STRM_CARD, .dest = 0 };
    coyote::localSg dst_sg = { .addr = dst_mem, .stream = coyote::STRM_CARD, .dest = 1 };

    // One row: the peak (over the transfer sizes) of the mean throughput
    std::filesystem::create_directories(out_dir);
    std::string csv_path = out_dir + "/throughput.csv";
    bool new_csv = !std::filesystem::exists(csv_path);
    std::ofstream csv(csv_path, std::ios::app);
    if (new_csv) {
        csv << "board,mem,mode,throughput_GiBps\n";
    }

    double peak = 0.0;
    for (unsigned int size = MIN_SIZE; size <= MAX_SIZE; size *= 2) {
        src_sg.len = size; dst_sg.len = size;

        // Throughput S/t: S = bytes read (and written) in one timed run
        std::vector<double> gibps;
        for (double t_ns : run_bench(coyote_thread, src_sg, dst_sg, src_mem, dst_mem, N_THROUGHPUT_REPS)) {
            gibps.push_back((double) N_THROUGHPUT_REPS * size / (t_ns / 1e9) / (1 << 30));
        }
        auto [bw_mean, bw_std] = mean_std(gibps);
        peak = std::max(peak, bw_mean);
        std::cout << "size = " << size << " B: " << bw_mean << " +/- " << bw_std << " GiB/s" << std::endl;
    }
    csv << board << ",ddr,loopback," << peak << "\n";

    std::cout << "Results written to " << csv_path << std::endl;
    return EXIT_SUCCESS;
}
