# High-Precision Bond Pricing Engine

Deterministic, high-throughput fixed-income pricing engine written in C++20 with zero external runtime dependencies.

## Architecture & Execution Flow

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
yubi-challenge-bond-pricing/
├── README.md              # Architecture overview and execution instructions
├── SUBMISSION.md          # Concise engineering write-up (<= 800 words)
├── Dockerfile             # Reproducible container with pinned GCC 12.2 / Make 4.3
├── Makefile               # One-command build, verification, and benchmark pipeline
├── CMakeLists.txt         # Standard CMake build definition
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
