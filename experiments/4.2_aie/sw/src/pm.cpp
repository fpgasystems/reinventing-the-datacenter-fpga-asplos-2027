// Sliding-window pattern matching on the AI Engine, the problem of ../gpu/swpm.cu: an FP32 stream of 1 GiB flows from host memory through
// the vFPGA of ../pm/hw into a chain of all 400 AI Engine tiles, each holding 512 values of the pattern (../pm/aie); the SSD of every
// position comes back to host memory and gets swpm.cu's certified match / no match verdict. The graph has to run (it starts with the card).
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <thread>
#include <vector>
#include <sys/mman.h>
#include <linux/mman.h>
#include <boost/program_options.hpp>

#include <coyote/cThread.hpp>

#include "pm_stream.h"

#define DEFAULT_VFPGA_ID 0
#define CLOCK_PERIOD_NS 4
#define TIMEOUT_S 10                    // no transfer completes for this long: the graph or the vFPGA stalled
#define HUGEPAGE (2 * 1024 * 1024UL)
#define IN_VALUES (8UL << 20)           // values per read request (32 MiB), two in flight
#define OUT_VALUES (4UL << 20)          // SSDs per write request (16 MiB), two in flight
#define AIE_GHZ 1.25                    // AIE_F of ../pm/hw/CMakeLists.txt
#define N_SAMPLES 4096                  // positions checked against FP64, besides the embedded copies

// Registers of the vFPGA (pm_regs.sv)
enum class Registers: uint32_t { START = 0, REQ_BEATS = 1, SENT = 2, RECEIVED = 3, CYCLES = 4 };

using Clock = std::chrono::steady_clock;

// swpm.cu: status 1 = match (certified or decided in FP64), 0 = uncertain, 2 = no match decided in FP64
struct Match { long long pos; float ssd; int status; };

static void parallel_for(size_t n, const std::function<void(size_t, size_t)> &f) {
    const size_t nt = std::max(1u, std::thread::hardware_concurrency());
    std::vector<std::thread> t;
    for (size_t i = 0; i < nt; i++) t.emplace_back(f, n * i / nt, n * (i + 1) / nt);
    for (auto &x: t) x.join();
}

int main(int argc, char *argv[]) {
    float thr;
    size_t n;
    uint32_t n_runs;
    boost::program_options::options_description runtime_options("Pattern matching options");
    runtime_options.add_options()
        ("thr,t", boost::program_options::value<float>(&thr)->default_value(0.10f), "Match if RMSE <= thr")
        ("values,n", boost::program_options::value<size_t>(&n)->default_value(1UL << 28), "Values of the stream (default 2^28, 1 GiB)")
        ("runs,r", boost::program_options::value<uint32_t>(&n_runs)->default_value(1), "Runs over the stream, each with all checks");
    boost::program_options::variables_map command_line_arguments;
    boost::program_options::store(boost::program_options::parse_command_line(argc, argv, runtime_options), command_line_arguments);
    boost::program_options::notify(command_line_arguments);
    if (n < 4 * (size_t)PM_WIN) throw std::runtime_error("The stream needs at least 4 windows of values");

    // The problem of swpm.cu
    const size_t P = n - PM_WIN + 1;
    const float gamma = pm_gamma(), T = pm_threshold(thr);
    printf("=== Sliding-Window Pattern Matching on the AI Engine (%d tiles, %.2f GHz) ===\n", PM_NT, AIE_GHZ);
    printf("WIN=%d  stream N=%zu (%.2f GiB)  positions P=%zu\n", PM_WIN, n, n * 4.0 / (1 << 30), P);
    printf("thr RMSE=%.4f -> SSD threshold T=%.2f | FP32 error bound gamma=%.3e (%.4f%%)\n", thr, T, gamma, gamma * 100.0);
    std::vector<float> pat(PM_WIN), S(n);
    pm_gen_pattern(pat.data());
    parallel_for(n, [&](size_t i0, size_t i1) { pm_gen_stream(S.data(), i0, i1); });
    pm_embed(S.data(), pat.data(), n);
    for (int e = 0; e < PM_N_EMBED; e++)
        printf("  embedded pattern @%lld  pert=%.4f (expected RMSE~%.4f)\n", pm_embed_off(e, n), PM_EMBED[e].pert, PM_EMBED[e].pert * 0.577f);

    // The run: positions up to whole write requests (the zeros after the stream give the extra positions), its input, and the buffers
    const size_t n_out = (P + OUT_VALUES - 1) / OUT_VALUES;
    const uint32_t nb = n_out * OUT_VALUES / PM_LANES;
    const size_t in_total = PM_PREFIX + pm_values(nb), n_in = (in_total + IN_VALUES - 1) / IN_VALUES;
    std::vector<float> prefix(PM_PREFIX);
    pm_prefix(prefix.data(), pat.data(), nb);

    const size_t in_bytes = IN_VALUES * 4, out_bytes = OUT_VALUES * 4, size = 2 * (in_bytes + out_bytes);
    void *ptr = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_HUGE_2MB, -1, 0);
    if (ptr == MAP_FAILED) { throw std::runtime_error("Could not allocate " + std::to_string(size / HUGEPAGE) + " huge pages of 2 MiB"); }
    float *in_buf[2] = {(float *)ptr, (float *)ptr + IN_VALUES};
    float *out_buf[2] = {(float *)ptr + 2 * IN_VALUES, (float *)ptr + 2 * IN_VALUES + OUT_VALUES};

    coyote::cThread coyote_thread(DEFAULT_VFPGA_ID, getpid());
    coyote_thread.userMap(ptr, size);
    auto write = [&](Registers reg, uint64_t val) { coyote_thread.setCSR(val, static_cast<uint32_t>(reg)); };
    auto read = [&](Registers reg) { return coyote_thread.getCSR(static_cast<uint32_t>(reg)); };

    // Input request k: values [k IN_VALUES, ...) of prefix, stream, zeros
    auto fill = [&](size_t k, float *dst) {
        const size_t b = k * IN_VALUES, e = std::min(b + IN_VALUES, in_total);
        for (size_t i = b; i < e;) {
            size_t m;
            if (i < PM_PREFIX) { m = std::min(e, (size_t)PM_PREFIX) - i; memcpy(dst + i - b, prefix.data() + i, m * 4); }
            else if (i < PM_PREFIX + n) { m = std::min(e, PM_PREFIX + n) - i; memcpy(dst + i - b, S.data() + i - PM_PREFIX, m * 4); }
            else { m = e - i; memset(dst + i - b, 0, m * 4); }
            i += m;
        }
        return (e - b) * 4;
    };

    // The positions checked against FP64: evenly spread, and the embedded copies with their neighbours
    std::vector<size_t> spos;
    for (size_t i = 0; i < N_SAMPLES; i++) spos.push_back(i * (P - 1) / (N_SAMPLES - 1));
    for (int e = 0; e < PM_N_EMBED; e++) for (int d = -1; d <= 1; d++) spos.push_back(pm_embed_off(e, n) + d);
    std::sort(spos.begin(), spos.end());
    spos.erase(std::unique(spos.begin(), spos.end()), spos.end());

    bool ok = true;
    double sum_ms = 0, best_ms = 1e30, worst_ms = 0;
    std::vector<Match> cand;
    std::vector<float> sval(spos.size());
    float min_ssd = 3.4e38f;
    long long min_pos = -1;
    uint64_t cycles = 0;
    for (uint32_t run = 0; run < n_runs; run++) {
        cand.clear();
        min_ssd = 3.4e38f;
        min_pos = -1;
        size_t si = 0;
        // Verdicts of write request k as soon as it is in host memory, as swpm.cu's kernel: certified no match dropped, the others kept
        auto classify = [&](size_t k, const float *ssd) {
            const size_t p0 = k * OUT_VALUES, p1 = std::min(p0 + OUT_VALUES, P);
            for (size_t p = p0; p < p1; p++) {
                const float v = ssd[p - p0];
                if (v < min_ssd) { min_ssd = v; min_pos = p; }
                const int c = pm_classify(v, T, gamma);
                if (c >= 0) cand.push_back({(long long)p, v, c});
            }
            for (; si < spos.size() && spos[si] < p1; si++) sval[si] = ssd[spos[si] - p0];
        };

        write(Registers::REQ_BEATS, out_bytes / 64);
        write(Registers::START, n_out * out_bytes / 64);
        coyote_thread.clearCompleted();
        size_t in_posted = 0, out_posted = 0, out_done = 0;
        auto post_in = [&]() {
            float *b = in_buf[in_posted % 2];
            coyote_thread.invoke(coyote::CoyoteOper::LOCAL_READ, coyote::localSg{b, (uint32_t)fill(in_posted, b), coyote::STRM_HOST, 0});
            in_posted++;
        };
        auto post_out = [&]() {
            coyote_thread.invoke(coyote::CoyoteOper::LOCAL_WRITE, coyote::localSg{out_buf[out_posted % 2], (uint32_t)out_bytes, coyote::STRM_HOST, 0});
            out_posted++;
        };

        auto begin = Clock::now(), last = begin;
        uint32_t rd_seen = 0, wr_seen = 0;
        while (in_posted < 2 && in_posted < n_in) post_in();
        while (out_posted < 2 && out_posted < n_out) post_out();
        while (out_done < n_out) {
            const uint32_t rd = coyote_thread.checkCompleted(coyote::CoyoteOper::LOCAL_READ);
            const uint32_t wr = coyote_thread.checkCompleted(coyote::CoyoteOper::LOCAL_WRITE);
            if (rd != rd_seen || wr != wr_seen) { rd_seen = rd; wr_seen = wr; last = Clock::now(); }
            // a buffer is free again when its last read has completed
            while (in_posted < n_in && rd + 1 >= in_posted) post_in();
            while (out_done < wr) {
                classify(out_done, out_buf[out_done % 2]);
                out_done++;
                if (out_posted < n_out) post_out();
            }
            if (Clock::now() - last > std::chrono::seconds(TIMEOUT_S)) {
                printf("Timeout: %u of %zu reads and %u of %zu writes done; %lu words to the AI Engine, %lu from it\n", rd, n_in, wr, n_out,
                       read(Registers::SENT), read(Registers::RECEIVED));
                throw std::runtime_error("Pattern matching did not complete; is the graph running? (reprogram the card)");
            }
        }
        const double ms = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
        cycles = read(Registers::CYCLES);
        sum_ms += ms, best_ms = std::min(best_ms, ms), worst_ms = std::max(worst_ms, ms);
        printf("Run %u: %.1f ms (vFPGA: %.1f ms from the first word into the AI Engine to the last SSD out of it)\n", run, ms, cycles * CLOCK_PERIOD_NS * 1e-6);

        // swpm.cu: uncertain positions decided in FP64
        int n_unc = 0;
        for (auto &m: cand) if (m.status == 0) { n_unc++; m.status = pm_ssd64(S.data(), pat.data(), m.pos) <= T ? 1 : 2; }
        int n_found = 0, n_not = 0;
        for (auto &m: cand) { if (m.status == 1) n_found++; else if (m.status == 2) n_not++; }

        // Checks: the embedded copies found, no other match, every checked SSD within the bound of swpm.cu around its FP64 value
        bool run_ok = true;
        for (int e = 0; e < PM_N_EMBED; e++)
            run_ok &= std::any_of(cand.begin(), cand.end(), [&](const Match &m) { return m.pos == pm_embed_off(e, n) && m.status == 1; });
        const int extra = std::count_if(cand.begin(), cand.end(), [&](const Match &m) {
            if (m.status != 1) return false;
            for (int e = 0; e < PM_N_EMBED; e++) if (m.pos == pm_embed_off(e, n)) return false;
            return true;
        });
        run_ok &= extra == 0;
        std::vector<double> ref(spos.size());
        parallel_for(spos.size(), [&](size_t i0, size_t i1) { for (size_t i = i0; i < i1; i++) ref[i] = pm_ssd64(S.data(), pat.data(), spos[i]); });
        size_t within = 0;
        double max_rel = 0;
        for (size_t i = 0; i < spos.size(); i++) {
            const double err = std::fabs((double)sval[i] - ref[i]);
            within += err <= gamma * ref[i] + 1e-30;
            max_rel = std::max(max_rel, ref[i] > 0 ? err / ref[i] : err);
        }
        run_ok &= within == spos.size();
        ok &= run_ok;

        if (run == n_runs - 1) {
            const double flop = 3.0 * (double)P * PM_WIN, peak = PM_NT * 8 * 2 * AIE_GHZ / 1e3, mean = sum_ms / n_runs;
            const double tflops = flop / (mean * 1e-3) / 1e12;
            printf("\n=== RESULT ===\n");
            printf("elapsed %.1f ms | %.2f TFLOP/s (%.1f%% of %.2f TFLOP/s FP32 peak) | %.3f GB/s stream in, %.3f GB/s SSDs out\n", mean, tflops,
                   100 * tflops / peak, peak, in_total * 4.0 / (mean * 1e-3) / 1e9, n_out * out_bytes / (mean * 1e-3) / 1e9);
            if (n_runs > 1) printf("runs: %u, min %.1f ms, max %.1f ms\n", n_runs, best_ms, worst_ms);
            printf("candidate positions (RMSE within uncertainty band of thr): %zu  (uncertain re-checked in FP64: %d)\n", cand.size(), n_unc);
            printf("MATCHES FOUND: %d   (FP64-resolved not-a-match: %d)\n", n_found, n_not);
            printf("global best SSD=%.4f -> best RMSE=%.5f (pos=%lld)\n", min_ssd, std::sqrt(min_ssd / PM_WIN), min_pos);
            for (size_t i = 0; i < cand.size() && i < 32; i++) {
                const Match &m = cand[i];
                printf("  pos=%lld  SSD=%.4f  RMSE=%.5f  -> %s\n", m.pos, m.ssd, std::sqrt(m.ssd / PM_WIN),
                       m.status == 1 ? "FOUND(certified/resolved)" : m.status == 2 ? "not-a-match(fp64)" : "uncertain");
            }
            printf("\nverification vs embedded ground truth:\n");
            for (int e = 0; e < PM_N_EMBED; e++) {
                const bool hit = std::any_of(cand.begin(), cand.end(), [&](const Match &m) { return m.pos == pm_embed_off(e, n) && m.status == 1; });
                printf("  @%lld pert=%.4f  -> %s\n", pm_embed_off(e, n), PM_EMBED[e].pert, hit ? "detected" : "NOT detected");
            }
            printf("matches at other positions: %d\n", extra);
            printf("SSDs within the FP32 bound of their FP64 value: %zu of %zu checked positions (max rel. error %.3e)\n", within, spos.size(), max_rel);
        }
    }
    munmap(ptr, size);
    printf("%s\n", ok ? "PASSED" : "FAILED");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
