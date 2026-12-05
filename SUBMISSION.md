**Submission Header:** Problem 1 - High-Precision Bond Pricing Engine
**Candidate Name:** YASH SAMPATRAJ RAKA
**Institution & Roll Identifier:** VELLORE INSTITUTE OF TECHNOLOGY | 23BSA10036
**GitHub Repository Link:** https://github.com/yash-raka/yubi-challenge-high-precision-bond-pricing-engine.git
**Target Commit Hash:** 3b2e3f0766c681965f1bc7e071aca3ff0bd4154b

## 1. Problem Definition
Institutional fixed-income platforms require deterministic valuation of heterogeneous bond instruments under strict financial conventions. Standard IEEE-754 floating-point pipelines suffer from rounding drift across threads, architectures, and compounding chains, while naive engines omit irregular stubs, calendar rolling, and demand-side price elasticity. This project delivers a zero-dependency C++20 engine computing exact cash-flow schedules, Clean/Dirty prices, Accrued Interest, Yield-to-Maturity (YTM), risk sensitivities, and Price Elasticity of Demand at high throughput.

## 2. Solution Approach with Use Case
End-to-end execution from an institutional desk perspective:
1. **Market & Reference Ingestion:** Load holiday calendars, zero-rate yield curves, and bond term sheets via `CsvLoader`.
2. **Schedule Construction:** Generate accrual and payment periods supporting fixed, zero-coupon, step-up, and amortizing structures with short/long stubs and EOM preservation.
3. **Curve Discounting & YTM Inversion:** Price cash flows using log-linear discount-factor interpolation with credit spreads, subtract exact accrued interest, and invert YTM.
4. **Risk & Demand Elasticity:** Compute Macaulay/Modified Duration, Convexity, DV01, and isoelastic demand clearing prices under +10% supply shocks.

**Key Trade-Off Rationale:** A custom 128-bit fixed-point `Decimal` type (scale $10^{12}$) with pure-integer `exp`/`ln` was chosen over `double` and external multiprecision libraries to guarantee bit-exact cross-platform determinism, zero network-dependent builds, and sub-50 µs per-bond latency.

## 3. User Interface Design
The engine exposes a deterministic CLI (`bond_pricer`) outputting an aligned fixed-width valuation ledger (Clean/Dirty Price, Accrued, YTM, Duration, Convexity, DV01, $\varepsilon_d$, $\varepsilon_y$, Supply-Shock Impact in bps) followed by single- vs. multi-threaded benchmark telemetry and parity verification.

## 4. System Architecture & Technical Approach
* **Arithmetic Core (`src/core/decimal.hpp`):** Fixed-point `int128_t` scaled by $10^{12}$ with banker's rounding. Transcendentals use range-reduced pure-integer Taylor/atanh series ($10^{18}$ internal scale), eliminating `libm` variance.
* **Calendar & Day-Count (`date.hpp`, `calendar.hpp`, `day_count.hpp`):** Howard Hinnant's $O(1)$ civil-date serial arithmetic, sorted-vector binary-search holiday lookup ($O(\log H)$), and six conventions (`ACT/360`, `ACT/365F`, `ACT/ACT ISDA`, `ACT/ACT ICMA`, `30/360 US`, `30E/360`).
* **YTM Solver (`pricing_engine.hpp`):** Safeguarded Newton-Raphson with bracketed bisection fallback ($10^{-10}$ tolerance), guaranteeing convergence on distressed and negative-yield instruments.
* **Elasticity Model (`elasticity.hpp`):** Isoelastic demand $Q(P)=Q_0(P/P_0)^{\varepsilon_d}$ links Modified Duration to yield elasticity via $\varepsilon_y = -\varepsilon_d D_{\text{mod}}$, solving clearing price $P^*=P(1+\Delta)^{1/\varepsilon_d}$.
* **Concurrency (`batch_engine.hpp`):** Static range-partitioned `std::thread` workers write to disjoint pre-allocated output slots with zero lock contention.

## 5. Invariants, Concurrency & Edge Conditions
Automated verification (`tests/test_suite.cpp`, 50 assertions) enforces six non-negotiable invariants across 500 randomized out-of-sample bonds plus adversarial cases:
1. **Bit-Exact Determinism:** Single-threaded and multi-threaded runs match identically on raw `int128_t` outputs.
2. **Accounting Identity:** $\text{Clean} + \text{Accrued} = \text{Dirty}$ holds with zero tolerance.
3. **YTM Round-Trip Parity:** $|\text{Price}(\text{YTM}(P)) - P| < 10^{-6}$.
4. **Strict Price-Yield Monotonicity:** $P(y+\Delta y) < P(y) < P(y-\Delta y)$.
5. **Taylor Bound:** Second-order Duration/Convexity approximation matches exact repricing within 0.005 for $\pm 10\text{ bps}$.
6. **Elasticity & Edge Cases:** Negative yields (-2%), distressed spreads (+45%), leap-day EOM schedules (`2024-02-29`), amortizing principal conservation, and weekend-rolled maturity dates.

## 6. Empirical Benchmarks & Performance Metrics
Measured on Debian 12 (`g++ 12.2.0 -std=c++20 -O3`, 8 vCPU container) pricing 20,000 perturbed bonds (8 heterogeneous templates across spreads -25 to +225 bps, settlement `2026-06-15`):
* **Single-Threaded:** 826.17 ms total | **24,208 bonds/sec** | p50: 35.09 µs | p95: 91.40 µs | p99: 203.00 µs.
* **Multi-Threaded (8 threads):** 335.52 ms total | **59,608 bonds/sec** | p50: 36.92 µs | p95: 93.49 µs | p99: 208.98 µs.
* **Parity:** 100% bit-exact raw `int128_t` agreement across all 20,000 bonds.

## 7. Trade-Off Analysis & Scalability Limits
* **Trade-Offs:** Pure-integer `exp`/`ln` trades ~2.5x compute overhead versus hardware `double` for guaranteed bit-exact determinism. Re-generating schedules per call trades memory reuse for stateless thread safety.
* **10x Scale Bottlenecks (200k+ bonds/sec):** Dynamic `std::vector<CashFlow>` heap allocations per bond and repeated `Decimal::pow` evaluations inside YTM iterations become the primary bottlenecks.
* **Remediation:** Introduce thread-local arena/slab allocators, cache immutable cash-flow schedules keyed by ISIN/term-sheet hash, and shard batches across NUMA-pinned worker pools with SIMD-batched discounting.

## 8. AI Assistance Audit Log (Mandatory)
* **Tools Utilized:** Gemini (C++20 architecture scaffolding and test-case brainstorming).
* **Diagnosed & Fixed Defect:** Initial generated test logic assumed settling on the unadjusted `maturity_date` (`2031-06-15`) always yields zero remaining cash flows. Because `2031-06-15` is a Sunday, `ModifiedFollowing` correctly rolls the final payment to Monday `2031-06-16`, leaving one active discounted cash flow on `2031-06-15`. Diagnosed the calendar-rolling discrepancy, separated adjusted vs. unadjusted maturity assertions, and added explicit regression coverage for weekend-rolled maturities.
