#include "core/calendar.hpp"
#include "core/date.hpp"
#include "core/decimal.hpp"
#include "engine/batch_engine.hpp"
#include "engine/csv_loader.hpp"
#include "finance/bond.hpp"
#include "finance/pricing_engine.hpp"
#include "finance/yield_curve.hpp"

#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace {

std::vector<yubi::finance::BondSpec> generate_stress_portfolio(
    const std::vector<yubi::finance::BondSpec>& seed,
    size_t target_count) {
    using yubi::core::Decimal;
    std::vector<yubi::finance::BondSpec> portfolio;
    portfolio.reserve(target_count);
    for (size_t i = 0; i < target_count; ++i) {
        yubi::finance::BondSpec b = seed[i % seed.size()];
        b.id = b.id + "_" + std::to_string(i);
        // Perturb spread deterministically across out-of-sample range [-25 bps, +225 bps]
        int64_t bps_offset = static_cast<int64_t>((i * 37) % 250) - 25;
        b.credit_spread += Decimal::from_int(bps_offset) * Decimal::from_string("0.0001");
        portfolio.push_back(std::move(b));
    }
    return portfolio;
}

void print_sample_table(const std::vector<yubi::finance::PricingResult>& results) {
    std::cout << "\n=== Sample Portfolio Valuation (Deterministic Fixed-Point 10^12) ===\n";
    std::cout << std::left
              << std::setw(14) << "BondID"
              << std::right
              << std::setw(12) << "CleanPx"
              << std::setw(12) << "Accrued"
              << std::setw(12) << "DirtyPx"
              << std::setw(10) << "YTM(%)"
              << std::setw(9)  << "ModDur"
              << std::setw(9)  << "Convx"
              << std::setw(9)  << "DV01"
              << std::setw(9)  << "Eps_d"
              << std::setw(9)  << "Eps_y"
              << std::setw(11) << "ImpactBps"
              << "\n";
    std::cout << std::string(116, '-') << "\n";

    yubi::core::Decimal hundred = yubi::core::Decimal::from_int(100);
    for (const auto& r : results) {
        std::cout << std::left << std::setw(14) << r.bond_id
                  << std::right
                  << std::setw(12) << r.clean_price.to_string(4)
                  << std::setw(12) << r.accrued_interest.to_string(4)
                  << std::setw(12) << r.dirty_price.to_string(4)
                  << std::setw(10) << (r.ytm * hundred).to_string(4)
                  << std::setw(9)  << r.modified_duration.to_string(4)
                  << std::setw(9)  << r.convexity.to_string(3)
                  << std::setw(9)  << r.dv01.to_string(4)
                  << std::setw(9)  << r.elasticity.price_elasticity_of_demand.to_string(2)
                  << std::setw(9)  << r.elasticity.yield_elasticity_of_demand.to_string(2)
                  << std::setw(11) << r.elasticity.price_impact_bps.to_string(2)
                  << "\n";
    }
}

void print_benchmark(const yubi::engine::BenchmarkStats& s, const std::string& label) {
    std::cout << "\n=== " << label << " ===\n"
              << "  Bonds Priced : " << s.total_bonds << "\n"
              << "  Threads Used : " << s.threads_used << "\n"
              << "  Total Time   : " << std::fixed << std::setprecision(2) << s.elapsed_ms << " ms\n"
              << "  Throughput   : " << std::fixed << std::setprecision(1) << s.throughput_bonds_per_sec << " bonds/sec\n"
              << "  Latency p50  : " << std::fixed << std::setprecision(2) << s.p50_us << " us\n"
              << "  Latency p95  : " << std::fixed << std::setprecision(2) << s.p95_us << " us\n"
              << "  Latency p99  : " << std::fixed << std::setprecision(2) << s.p99_us << " us\n"
              << "  Latency max  : " << std::fixed << std::setprecision(2) << s.max_us << " us\n";
}

}  // namespace

int main(int argc, char** argv) {
    std::string data_dir = "data";
    std::string settlement_str = "2026-06-15";
    size_t bench_count = 20000;
    unsigned int threads = 0;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--data-dir" && i + 1 < argc) {
            data_dir = argv[++i];
        } else if (arg == "--settlement" && i + 1 < argc) {
            settlement_str = argv[++i];
        } else if (arg == "--bench-count" && i + 1 < argc) {
            bench_count = static_cast<size_t>(std::stoull(argv[++i]));
        } else if (arg == "--threads" && i + 1 < argc) {
            threads = static_cast<unsigned int>(std::stoul(argv[++i]));
        }
    }

    try {
        auto calendar = yubi::engine::CsvLoader::load_holidays(data_dir + "/holidays.csv");
        auto curve = yubi::engine::CsvLoader::load_yield_curve(data_dir + "/yield_curve.csv");
        auto sample_bonds = yubi::engine::CsvLoader::load_bonds(data_dir + "/sample_bonds.csv");
        auto settlement = yubi::core::Date::parse_iso(settlement_str);

        auto sample_out = yubi::engine::BatchPricingEngine::run(
            sample_bonds, curve, calendar, settlement, 1);
        print_sample_table(sample_out.results);

        auto stress_portfolio = generate_stress_portfolio(sample_bonds, bench_count);
        auto st_out = yubi::engine::BatchPricingEngine::run(
            stress_portfolio, curve, calendar, settlement, 1);
        print_benchmark(st_out.stats, "Single-Threaded Stress Benchmark");

        auto mt_out = yubi::engine::BatchPricingEngine::run(
            stress_portfolio, curve, calendar, settlement, threads);
        print_benchmark(mt_out.stats, "Multi-Threaded Stress Benchmark");

        // Verify bit-exact parity between single-threaded and multi-threaded execution
        for (size_t i = 0; i < stress_portfolio.size(); ++i) {
            if (st_out.results[i].dirty_price.raw() != mt_out.results[i].dirty_price.raw() ||
                st_out.results[i].ytm.raw() != mt_out.results[i].ytm.raw()) {
                std::cerr << "FATAL: Non-deterministic mismatch at index " << i << "\n";
                return 1;
            }
        }
        std::cout << "\n[PASS] Bit-exact determinism verified across "
                  << stress_portfolio.size() << " bonds (ST vs MT raw int128 parity).\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << "\n";
        return 1;
    }
}
