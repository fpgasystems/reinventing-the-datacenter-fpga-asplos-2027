/**
 * This file is part of Coyote <https://github.com/fpgasystems/Coyote>
 *
 * MIT Licence
 * Copyright (c) 2025-2026, Systems Group, ETH Zurich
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

#include <cmath>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <memory>
#include <numeric>

#include <boost/program_options.hpp>

#include <coyote/cBench.hpp>
#include <coyote/cThread.hpp>

#define N_IN_FLIGHT 32
#define N_RUNS      50
#define N_WARMUPS   10

#define MIN_SIZE    256
#define MAX_SIZE    (4 * 1024 * 1024)

namespace po = boost::program_options;

static std::pair<double, double> mean_std(const std::vector<double>& v) {
    double m = std::accumulate(v.begin(), v.end(), 0.0) / v.size();
    double var = 0.0;
    for (double x : v) var += (x - m) * (x - m);
    return {m, std::sqrt(var / v.size())};
}

int main(int argc, char* argv[]) {
    std::string board, out_dir;
    unsigned int gen, clock_mhz, n_devices;

    po::options_description opts("PCIe throughput benchmark: host => vFPGA (pass-through) => host");
    opts.add_options()
        ("board",   po::value<std::string>(&board)->required(),          "Board of the bitstream, e.g. u55c or v80 (CSV label)")
        ("gen",     po::value<unsigned int>(&gen)->required(),           "PCIe generation of the bitstream, e.g. 3 or 4 (CSV label)")
        ("clock",   po::value<unsigned int>(&clock_mhz)->required(),     "Shell clock of the bitstream [MHz], e.g. 250 or 410 (CSV label)")
        ("devices", po::value<unsigned int>(&n_devices)->default_value(1), "Number of Coyote devices (PCIe controllers) driven concurrently")
        ("out",     po::value<std::string>(&out_dir)->default_value("."), "Output directory of the CSV");

    po::variables_map vm;
    try {
        po::store(po::parse_command_line(argc, argv, opts), vm);
        po::notify(vm);
    } catch (const po::error& e) {
        std::cerr << "Error: " << e.what() << "\n\n" << opts << "\n";
        return EXIT_FAILURE;
    }

    // One cThread and one source/destination buffer pair per device
    std::vector<std::unique_ptr<coyote::cThread>> cths;
    std::vector<int*> src, dst;
    std::vector<coyote::localSg> src_sg(n_devices), dst_sg(n_devices);
    for (unsigned int d = 0; d < n_devices; d++) {
        cths.emplace_back(new coyote::cThread(0, getpid(), d));
        src.push_back((int*) cths[d]->getMem({coyote::CoyoteAllocType::HPF, MAX_SIZE}));
        dst.push_back((int*) cths[d]->getMem({coyote::CoyoteAllocType::HPF, MAX_SIZE}));
        if (!src[d] || !dst[d]) throw std::runtime_error("Hugepage allocation failed");
        for (size_t i = 0; i < MAX_SIZE / sizeof(int); i++) src[d][i] = rand() % 1024 - 512;
        src_sg[d].addr = src[d];
        dst_sg[d].addr = dst[d];
    }

    std::filesystem::create_directories(out_dir);
    std::string csv_path = out_dir + "/pci_" + board + "_gen" + std::to_string(gen) + "_" + std::to_string(n_devices) + "dev.csv";
    std::ofstream csv(csv_path);
    if (!csv) throw std::runtime_error("Cannot open " + csv_path);
    csv << "board,pcie_gen,clock_MHz,mode,devices,size_B,n_in_flight,n_runs,throughput_mean_GiBps,throughput_std_GiBps\n";

    for (uint32_t size = MIN_SIZE; size <= MAX_SIZE; size *= 2) {
        // Set-up SG entries
        for (unsigned int d = 0; d < n_devices; d++) {
            src_sg[d].len = size;
            dst_sg[d].len = size;
            std::memset(dst[d], 0, size);
        }

        // Benchmark loop
        coyote::cBench bench(N_RUNS, N_WARMUPS);
        auto prep = [&]() { for (auto& c : cths) c->clearCompleted(); };
        auto fn = [&]() {
            for (int i = 0; i < N_IN_FLIGHT; i++)
                for (unsigned int d = 0; d < n_devices; d++)
                    cths[d]->invoke(coyote::CoyoteOper::LOCAL_TRANSFER, src_sg[d], dst_sg[d]);
            for (auto& c : cths)
                while (c->checkCompleted(coyote::CoyoteOper::LOCAL_TRANSFER) != N_IN_FLIGHT) {}
        };
        bench.execute(fn, prep);

        // Check correctness
        for (unsigned int d = 0; d < n_devices; d++)
            if (std::memcmp(src[d], dst[d], size))
                throw std::runtime_error("Loopback check failed on device " + std::to_string(d) + ", size " + std::to_string(size));

        // Store results
        const double bytes = (double) n_devices * N_IN_FLIGHT * size;
        std::vector<double> gibps;
        for (double t_ns : bench.getAll())
            gibps.push_back(bytes / (t_ns / 1e9) / (1 << 30));
        auto [bw_mean, bw_std] = mean_std(gibps);

        csv << board << "," << gen << "," << clock_mhz << ",loopback," << n_devices << "," << size << "," << N_IN_FLIGHT << "," << N_RUNS << ","
            << bw_mean << "," << bw_std << "\n";
        std::cout << "size = " << size << " B: " << bw_mean << " +/- " << bw_std << " GiB/s\n";
    }

    std::cout << "Results written to " << csv_path << "\n";
    return EXIT_SUCCESS;
}
