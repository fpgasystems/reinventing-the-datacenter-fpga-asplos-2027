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

#include <iostream>
#include <fstream>
#include <filesystem>
#include <numeric>
#include <cmath>

#include <boost/program_options.hpp>
#include <coyote/cThread.hpp>
#include <coyote/cBench.hpp>

// Configuration of the hardware (hw/CMakeLists.txt)
#define N_REGIONS  4
#define N_CARD_AXI 7
#define ACLK_MHZ   200

namespace po = boost::program_options;
using namespace coyote;

static std::pair<double, double> mean_std(const std::vector<double>& v) {
    double m = std::accumulate(v.begin(), v.end(), 0.0) / v.size();
    double sq = 0.0;
    for (double x : v) sq += (x - m) * (x - m);
    return {m, std::sqrt(sq / v.size())};
}

int main(int argc, char* argv[]) {
    unsigned int size, runs;
    std::string out_dir;

    po::options_description opts("Coyote HBM Channel Scaling Benchmark: reads on 1 to N_REGIONS * N_CARD_AXI HBM channels");
    opts.add_options()
        ("size,s",
         po::value<unsigned int>(&size)->default_value(32 * 1024 * 1024),
         "Transfer size per channel [B]")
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
    } catch (const po::error& e) {
        std::cerr << "Error: " << e.what() << "\n\n" << opts << "\n";
        return EXIT_FAILURE;
    }

    // ── Set up vFPGAs and one buffer per channel (channel k -> vFPGA k / N_CARD_AXI) ──

    std::vector<std::unique_ptr<cThread>> coyote_threads;
    std::vector<localSg> sgs;

    for (int i = 0; i < N_REGIONS; i++) {
        coyote_threads.emplace_back(new cThread(i, getpid()));
        for (int k = 0; k < N_CARD_AXI; k++) {
            void* mem = coyote_threads[i]->getMem(
                {.alloc = CoyoteAllocType::HPF, .size = size, .mem_block = k});
            if (!mem)
                throw std::runtime_error("Hugepage allocation failed for vfpga "
                                         + std::to_string(i) + " block " + std::to_string(k));

            syncSg sync_sg = {.addr = mem, .len = size};
            coyote_threads[i]->invoke(CoyoteOper::LOCAL_OFFLOAD, sync_sg);

            sgs.push_back({.addr = mem, .len = size, .stream = STRM_CARD, .dest = (uint32_t) k});
        }
    }

    std::filesystem::create_directories(out_dir);
    std::string csv_path = out_dir + "/hbm_scaling.csv";
    std::ofstream csv(csv_path);
    if (!csv) throw std::runtime_error("Cannot open " + csv_path);
    csv << "board,hbm_impl,clock_MHz,n_regions,n_card_axi,n_channels,size_B,n_runs,"
           "throughput_mean_GiBps,throughput_std_GiBps\n";

    // ── Benchmark: the first n channels read concurrently ────────────────────

    for (unsigned int channels = 1; channels <= sgs.size(); channels++) {
        cBench bench(runs, /*n_warmups=*/10);

        auto prep_fn = [&]() {
            for (auto& t : coyote_threads)
                t->clearCompleted();
        };

        auto bench_fn = [&]() {
            for (unsigned int c = 0; c < channels; c++)
                coyote_threads[c / N_CARD_AXI]->invoke(CoyoteOper::LOCAL_READ, sgs[c]);

            for (unsigned int i = 0; i * N_CARD_AXI < channels; i++)
                while ((unsigned int) coyote_threads[i]->checkCompleted(CoyoteOper::LOCAL_READ)
                        != std::min(channels - i * N_CARD_AXI, (unsigned int) N_CARD_AXI)) {}
        };

        bench.execute(bench_fn, prep_fn);

        std::vector<double> tput_gib;
        for (double t_ns : bench.getAll())
            tput_gib.push_back((double) size * channels / (t_ns * 1e-9) / (1 << 30));
        auto [tput_mean, tput_std] = mean_std(tput_gib);

        csv << "v80,block," << ACLK_MHZ << "," << N_REGIONS << "," << N_CARD_AXI << "," << channels << ","
            << size << "," << runs << "," << tput_mean << "," << tput_std << "\n";
        std::cout << "channels = " << channels << ": " << tput_mean << " +/- " << tput_std << " GiB/s\n";
    }

    std::cout << "Results written to " << csv_path << "\n";
    return EXIT_SUCCESS;
}
