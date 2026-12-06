# High-Precision Bond Pricing Engine

Deterministic, high-throughput fixed-income pricing engine written in C++20 with zero external runtime dependencies.

## Architecture & Execution Flow

![C++20 High-Precision Bond Pricing Engine System Architecture](docs/architecture.png)

```mermaid
flowchart LR
    CSV["data/*.csv<br/>Term Sheets, Zero Curve, Holidays"] --> Loader["engine::CsvLoader<br/>Validated Specs, Curve & Calendar"]
    Loader --> Batch["engine::BatchPricingEngine<br/>Static Work-Partitioned Threads"]
    Batch --> Sched["finance::ScheduleGenerator<br/>Stubs, EOM, Rolling, 6 Day-Counts,<br/>Fixed/Zero/Step-Up/Amortizing"]
    Batch --> Price["finance::BondPricingEngine<br/>128-bit Fixed-Point (10^12),<br/>Log-Linear Curve, YTM, Duration/Convexity/DV01"]
    Batch --> Elast["finance::ElasticityModel<br/>eps_d, eps_y, +10% Supply Shock (bps)"]
```

```text
data/*.csv (Term Sheets, Zero Curve, Holiday Calendar)
        │
        ▼
[engine::CsvLoader] ──► Validated BondSpec / YieldCurve / HolidayCalendar
        │
        ▼
[engine::BatchPricingEngine] (Static work-partitioned thread pool)
        │
        ├─► [finance::ScheduleGenerator]
        │     ├── Front/Back Stubs (Short/Long) & EOM Preservation
        │     ├── Business-Day Rolling (Following, ModFollowing, Preceding, Unadjusted)
        │     ├── Day-Count Fractions (ACT/360, ACT/365F, ACT/ACT ISDA & ICMA, 30/360 US, 30E/360)
        │     └── Fixed, Zero-Coupon, Step-Up & Amortizing Principal Schedules
        │
        ├─► [finance::BondPricingEngine] (128-bit Fixed-Point Decimal, Scale 10^12)
        │     ├── Log-Linear Discount Factor Curve Valuation (Dirty, Accrued, Clean)
        │     ├── Safeguarded Newton-Raphson + Bisection YTM Solver
        │     └── Macaulay Duration, Modified Duration, Convexity, DV01
        │
        └─► [finance::ElasticityModel]
              ├── Isoelastic Price Elasticity of Demand (eps_d)
              ├── Yield Elasticity of Demand (eps_y = -eps_d * D_mod)
              └── +10% Supply-Shock Clearing Price & Impact (bps)
```

## Repository Structure

```text
yubi-challenge-high-precision-bond-pricing-engine/
├── README.md              # Architecture overview and execution instructions
├── SUBMISSION.md          # Concise engineering write-up (<= 800 words)
├── Dockerfile             # Reproducible container with pinned GCC 12.2 / Make 4.3
├── Makefile               # One-command build, verification, and benchmark pipeline
├── CMakeLists.txt         # Standard CMake build definition
├── docs/                  # Architecture diagram assets (architecture.png)
├── data/                  # Sample bond portfolio, yield curve, and holiday calendar
├── src/
│   ├── core/              # Decimal (int128 fixed-point), civil Date, HolidayCalendar
│   ├── finance/           # Day-count, YieldCurve, Schedule, BondPricingEngine, Elasticity
│   ├── engine/            # Multi-threaded BatchPricingEngine and CSV loader
│   └── main.cpp           # CLI entrypoint
└── tests/
    └── test_suite.cpp     # Unit, edge-case, adversarial, and invariant verification suite
```

## Quick Start (One-Command Execution)

### Local (`make`)
Requires `g++` (C++20) and `make`:
```bash
make run
```
This compiles both binaries with `-std=c++20 -O3 -Wall -Wextra -Werror -pedantic`, executes the 50-assertion invariant verification suite, prices the sample portfolio, runs single-threaded vs. multi-threaded 20,000-bond stress benchmarks, and asserts bit-exact `int128` parity across threads. Total runtime is under 5 seconds.

### Containerized (`docker`)
```bash
docker build -t yubi-bond-pricer .
docker run --rm yubi-bond-pricer
```

### Custom CLI Options
```bash
./build/bond_pricer --data-dir data --settlement 2026-06-15 --bench-count 50000 --threads 8
```

## Why This Architecture Stands Out

- **Zero Floating-Point Drift Across Threads:** Uses a custom `int128` fixed-point `Decimal` type (`10^12` scale) with banker's rounding and pure-integer `exp` / `ln` (`10^18` internal scale) instead of `double` or external bignum libraries, eliminating cross-thread and `libm` rounding variance.
- **Institutional Schedule & Convention Coverage:** Handles front/back stubs (short/long), end-of-month (EOM) preservation, business-day rolling (`Following`, `ModFollowing`, `Preceding`, `Unadjusted`), holiday calendars, six day-count conventions (`ACT/360`, `ACT/365F`, `ACT/ACT ISDA`, `ACT/ACT ICMA`, `30/360 US`, `30E/360`), and fixed, zero-coupon, step-up, and amortizing structures.
- **Complete Valuation, Risk & Elasticity Pipeline:** Computes Clean Price, Accrued Interest, Dirty Price, Yield-to-Maturity (safeguarded Newton-Raphson with bracketed bisection fallback), Macaulay/Modified Duration, Convexity, DV01, and isoelastic supply-shock clearing price impact (`Eps_d`, `Eps_y`, `ImpactBps`).
- **Verified Determinism & Throughput:** Passes 50 automated invariant assertions and achieves bit-exact `int128` parity across 20,000 bonds between single-threaded and multi-threaded runs.

## Verification & Benchmark Snapshot (20,000 Bonds)

- **Invariant Verification:** `50 / 50` assertions passed (`0` failed), covering accounting identity (`Clean + Accrued = Dirty`), YTM round-trip accuracy, price-yield monotonicity, Taylor duration/convexity bounds, weekend-rolled maturities, leap-day EOM schedules, negative yields, and distressed spreads.
- **Bit-Exact Determinism:** Verified raw `int128` output parity across 20,000 bonds between single-threaded and multi-threaded execution.
- **Sample Benchmark Reference (`g++ 12.2.0 -std=c++20 -O3`, 20,000 bonds):**
  - Single-threaded (`1` thread): `413.66 ms` (`48,348.3 bonds/sec`), latency p50 `20.43 us`, p95 `40.75 us`, p99 `106.46 us`, max `176.94 us`.
  - Multi-threaded (`16` threads): `40.64 ms` (`492,089.7 bonds/sec`), latency p50 `28.97 us`, p95 `59.02 us`, p99 `149.18 us`, max `840.69 us`.

## Engineering Trade-Offs & Scalability Notes

- **Fixed-Point `10^12` vs. IEEE-754 `double`:** Trades extra care around intermediate `int128` scaling/overflow for deterministic cross-thread and cross-platform results.
- **Pure-Integer `exp` / `ln` vs. `libm` / External Bignums:** Avoids external dependencies and platform `libm` rounding differences at the cost of higher arithmetic cycles than raw hardware `double`.
- **Scaling Beyond 200k+ Bonds/Sec:** Moving from per-bond heap allocations to arena/slab allocators, caching immutable schedules by bond/term-sheet key, and NUMA-aware worker partitioning are the natural next steps for higher throughput.