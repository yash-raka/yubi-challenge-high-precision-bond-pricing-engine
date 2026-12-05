#pragma once

#include "../core/calendar.hpp"
#include "../core/date.hpp"
#include "../finance/bond.hpp"
#include "../finance/pricing_engine.hpp"
#include "../finance/yield_curve.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <thread>
#include <vector>

namespace yubi::engine {

struct BenchmarkStats {
    size_t total_bonds = 0;
    unsigned int threads_used = 1;
    double elapsed_ms = 0.0;
    double throughput_bonds_per_sec = 0.0;
    double p50_us = 0.0;
    double p95_us = 0.0;
    double p99_us = 0.0;
    double max_us = 0.0;
};

struct BatchOutput {
    std::vector<finance::PricingResult> results;
    BenchmarkStats stats;
};

class BatchPricingEngine {
public:
    static BatchOutput run(
        const std::vector<finance::BondSpec>& bonds,
        const finance::YieldCurve& curve,
        const core::HolidayCalendar& calendar,
        const core::Date& settlement_date,
        unsigned int num_threads = 0) {
        BatchOutput out;
        const size_t n = bonds.size();
        if (n == 0) return out;

        if (num_threads == 0) {
            num_threads = std::max(1U, std::thread::hardware_concurrency());
        }
        num_threads = std::min<unsigned int>(num_threads, static_cast<unsigned int>(n));

        out.results.resize(n);
        std::vector<int64_t> latencies_ns(n, 0);

        auto t_start = std::chrono::steady_clock::now();

        if (num_threads == 1) {
            worker(bonds, curve, calendar, settlement_date, 0, n, out.results, latencies_ns);
        } else {
            std::vector<std::thread> workers;
            workers.reserve(num_threads);
            size_t chunk = (n + num_threads - 1) / num_threads;
            for (unsigned int t = 0; t < num_threads; ++t) {
                size_t begin = t * chunk;
                size_t end = std::min(n, begin + chunk);
                if (begin >= end) break;
                workers.emplace_back(
                    worker,
                    std::cref(bonds),
                    std::cref(curve),
                    std::cref(calendar),
                    std::cref(settlement_date),
                    begin,
                    end,
                    std::ref(out.results),
                    std::ref(latencies_ns));
            }
            for (auto& w : workers) {
                w.join();
            }
        }

        auto t_end = std::chrono::steady_clock::now();
        double elapsed_ns = static_cast<double>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(t_end - t_start).count());

        std::sort(latencies_ns.begin(), latencies_ns.end());
        auto pct = [&](double p) -> double {
            size_t idx = static_cast<size_t>(p * static_cast<double>(n - 1));
            return static_cast<double>(latencies_ns[idx]) / 1000.0;
        };

        out.stats.total_bonds = n;
        out.stats.threads_used = num_threads;
        out.stats.elapsed_ms = elapsed_ns / 1e6;
        out.stats.throughput_bonds_per_sec =
            (elapsed_ns > 0.0) ? (static_cast<double>(n) * 1e9 / elapsed_ns) : 0.0;
        out.stats.p50_us = pct(0.50);
        out.stats.p95_us = pct(0.95);
        out.stats.p99_us = pct(0.99);
        out.stats.max_us = static_cast<double>(latencies_ns.back()) / 1000.0;

        return out;
    }

private:
    static void worker(
        const std::vector<finance::BondSpec>& bonds,
        const finance::YieldCurve& curve,
        const core::HolidayCalendar& calendar,
        const core::Date& settlement_date,
        size_t begin,
        size_t end,
        std::vector<finance::PricingResult>& results,
        std::vector<int64_t>& latencies_ns) {
        for (size_t i = begin; i < end; ++i) {
            auto s = std::chrono::steady_clock::now();
            results[i] = finance::BondPricingEngine::price_bond(
                bonds[i], curve, calendar, settlement_date);
            auto e = std::chrono::steady_clock::now();
            latencies_ns[i] = std::chrono::duration_cast<std::chrono::nanoseconds>(e - s).count();
        }
    }
};

}  // namespace yubi::engine
