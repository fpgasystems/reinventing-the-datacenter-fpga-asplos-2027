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

#include <chrono>
#include <cstdlib>
#include <string>
#include <thread>

#include <boost/program_options.hpp>

#include <coyote/cRcnfg.hpp>

namespace po = boost::program_options;

// Loads a partial bitstream into vFPGA 0, --iters times. The Coyote driver logs the time of each
// reconfiguration to the kernel log; scripts/run_dfx_bench.py runs this binary and reads it from there.
int main(int argc, char* argv[]) {
    std::string bitstream_path;
    int iters;

    po::options_description opts("DFX Reconfiguration Benchmark Options");
    opts.add_options()
        ("bitstream,b", po::value<std::string>(&bitstream_path)->required(), "Path to partial bitstream (.bin on the U55C, .pdi on the V80)")
        ("iters,i",     po::value<int>(&iters)->default_value(5),            "Number of repetitions");

    po::variables_map vm;
    po::store(po::parse_command_line(argc, argv, opts), vm);
    po::notify(vm);

    coyote::cRcnfg rcnfg(0);
    for (int i = 0; i < iters; ++i) {
        rcnfg.reconfigureApp(bitstream_path, 0);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    return EXIT_SUCCESS;
}
