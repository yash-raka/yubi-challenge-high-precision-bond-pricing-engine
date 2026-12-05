#include "../src/core/calendar.hpp"
#include "../src/core/date.hpp"
#include "../src/core/decimal.hpp"
#include "../src/engine/batch_engine.hpp"
#include "../src/finance/bond.hpp"
#include "../src/finance/day_count.hpp"
#include "../src/finance/elasticity.hpp"
#include "../src/finance/pricing_engine.hpp"
#include "../src/finance/schedule.hpp"
#include "../src/finance/yield_curve.hpp"

#include <cmath>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using yubi::core::BusinessDayConvention;
using yubi::core::Date;
using yubi::core::Decimal;
using yubi::core::HolidayCalendar;
using yubi::engine::BatchPricingEngine;
using yubi::finance::BondPricingEngine;
using yubi::finance::BondSpec;
using yubi::finance::CurveNode;
using yubi::finance::DayCountConvention;
using yubi::finance::ElasticityModel;
using yubi::finance::ScheduleGenerator;
using yubi::finance::StubRule;
using yubi::finance::YieldCurve;

namespace {

int g_passed = 0;
int g_failed = 0;

void expect_true(bool cond, const std::string& msg) {
    if (cond) {
        ++g_passed;
    } else {
        ++g_failed;
        std::cerr << "[FAIL] " << msg << "\n";
    }
}

void expect_near(Decimal actual, Decimal expected, Decimal tol, const std::string& msg) {
    Decimal diff = (actual - expected).abs();
    if (diff <= tol) {
        ++g_passed;
    } else {
        ++g_failed;
        std::cerr << "[FAIL] " << msg
                  << " | actual=" << actual.to_string(10)
                  << " expected=" << expected.to_string(10)
                  << " diff=" << diff.to_string(10) << "\n";
    }
}

void test_decimal_arithmetic_and_transcendentals() {
    Decimal a = Decimal::from_string("123.456789012345");
    Decimal b = Decimal::from_string("0.000000000001");
    expect_true((a - a) == Decimal::zero(), "Decimal exact zero subtraction");
    expect_true(Decimal::from_string("0.1") + Decimal::from_string("0.2") == Decimal::from_string("0.3"),
                "Decimal exact 0.1 + 0.2 == 0.3");
    expect_true((b * Decimal::from_int(1000000000000LL)) == Decimal::one(),
                "Decimal exact 10^-12 * 10^12 == 1");

    // exp/ln round-trip accuracy across negative and positive domains
    std::vector<std::string> xs = {"-5.25", "-1.0", "-0.0725", "0.0", "0.0725", "1.0", "3.5"};
    for (const auto& s : xs) {
        Decimal x = Decimal::from_string(s);
        Decimal ex = Decimal::exp(x);
        Decimal back = Decimal::ln(ex);
        expect_near(back, x, Decimal::from_string("0.000000001"),
                    "ln(exp(x)) == x for x=" + s);
        expect_near(ex, Decimal::from_double(std::exp(x.to_double())),
                    Decimal::from_string("0.00000001"),
                    "Decimal::exp matches std::exp for x=" + s);
    }

    // Division by zero throws
    bool threw = false;
    try {
        (void)(Decimal::one() / Decimal::zero());
    } catch (const std::domain_error&) {
        threw = true;
    }
    expect_true(threw, "Decimal division by zero throws domain_error");
}

void test_day_count_conventions() {
    // ACT/360
    expect_near(
        yubi::finance::year_fraction(Date(2026, 1, 1), Date(2026, 7, 1), DayCountConvention::ACT_360),
        Decimal::from_int(181) / Decimal::from_int(360),
        Decimal::from_string("0.000000000001"),
        "ACT/360 Jan 1 to Jul 1 2026");

    // ACT/ACT ISDA spanning leap year 2024 and non-leap year 2025
    // 2024-07-01 to 2025-07-01: 184/366 + 181/365
    Decimal expected_isda = Decimal::from_int(184) / Decimal::from_int(366) +
                            Decimal::from_int(181) / Decimal::from_int(365);
    expect_near(
        yubi::finance::year_fraction(Date(2024, 7, 1), Date(2025, 7, 1), DayCountConvention::ACT_ACT_ISDA),
        expected_isda,
        Decimal::from_string("0.00000000001"),
        "ACT/ACT ISDA leap-year split 2024-2025");

    // 30/360 US February EOM rule: Feb 28 2025 to Feb 28 2026 -> 1.000000
    expect_near(
        yubi::finance::year_fraction(Date(2025, 2, 28), Date(2026, 2, 28), DayCountConvention::THIRTY_360_US),
        Decimal::one(),
        Decimal::from_string("0.000000000001"),
        "30/360 US Feb EOM to Feb EOM == 1.0");

    // 30/360 US Feb 28 2025 to Mar 31 2025 -> d1 becomes 30, d2 becomes 30 => 30/360
    expect_near(
        yubi::finance::year_fraction(Date(2025, 2, 28), Date(2025, 3, 31), DayCountConvention::THIRTY_360_US),
        Decimal::from_int(30) / Decimal::from_int(360),
        Decimal::from_string("0.000000000001"),
        "30/360 US Feb EOM to Mar 31 == 30/360");

    // ACT/ACT ICMA exact full semi-annual period == 0.5
    expect_near(
        yubi::finance::year_fraction(Date(2026, 1, 15), Date(2026, 7, 15),
                                     DayCountConvention::ACT_ACT_ICMA,
                                     Date(2026, 1, 15), Date(2026, 7, 15), 2),
        Decimal::from_string("0.5"),
        Decimal::from_string("0.000000000001"),
        "ACT/ACT ICMA regular semi-annual period == 0.5");
}

void test_calendar_and_schedule_edge_cases() {
    HolidayCalendar cal({Date(2026, 1, 26), Date(2026, 8, 15)});
    // 2026-01-31 is Saturday. ModifiedFollowing must roll back to Friday 2026-01-30 to stay in January.
    Date rolled = cal.adjust(Date(2026, 1, 31), BusinessDayConvention::ModifiedFollowing);
    expect_true(rolled == Date(2026, 1, 30), "ModifiedFollowing rolls month-end Saturday back to Friday");

    // Following rolls Saturday 2026-01-31 to Monday 2026-02-02
    Date fwd = cal.adjust(Date(2026, 1, 31), BusinessDayConvention::Following);
    expect_true(fwd == Date(2026, 2, 2), "Following rolls Saturday to Monday");

    // Amortizing bond principal conservation invariant: sum(principal_amount) == face_value
    BondSpec amort;
    amort.id = "AMORT_TEST";
    amort.issue_date = Date(2024, 1, 15);
    amort.maturity_date = Date(2029, 1, 15);
    amort.face_value = Decimal::from_int(1000);
    amort.coupon_rate = Decimal::from_string("0.08");
    amort.frequency = 2;
    amort.annual_amortization_pct = Decimal::from_string("0.10");

    auto flows = ScheduleGenerator::generate(amort, cal);
    Decimal total_principal = Decimal::zero();
    for (const auto& cf : flows) {
        total_principal += cf.principal_amount;
        expect_true(cal.is_business_day(cf.payment_date), "Every adjusted payment date is a business day");
    }
    expect_true(total_principal == amort.face_value,
                "Amortizing schedule principal conservation == face_value");
}

void test_invariants_across_randomized_out_of_sample_bonds() {
    HolidayCalendar cal({Date(2026, 1, 26), Date(2026, 10, 2), Date(2026, 12, 25)});
    YieldCurve curve({
        {Decimal::from_string("0.5"),  Decimal::from_string("0.062")},
        {Decimal::from_string("2.0"),  Decimal::from_string("0.068")},
        {Decimal::from_string("5.0"),  Decimal::from_string("0.072")},
        {Decimal::from_string("10.0"), Decimal::from_string("0.075")},
        {Decimal::from_string("30.0"), Decimal::from_string("0.078")}
    });
    Date settlement(2026, 6, 15);

    std::mt19937_64 rng(20261205ULL);
    std::uniform_int_distribution<int> tenor_dist(1, 25);
    std::uniform_int_distribution<int> cpn_bps_dist(0, 1400);
    std::uniform_int_distribution<int> spread_bps_dist(-200, 450);
    std::uniform_int_distribution<int> freq_idx_dist(0, 3);
    std::uniform_int_distribution<int> dcc_idx_dist(0, 5);
    const int freqs[4] = {0, 1, 2, 4};
    const DayCountConvention dccs[6] = {
        DayCountConvention::ACT_360,
        DayCountConvention::ACT_365F,
        DayCountConvention::ACT_ACT_ISDA,
        DayCountConvention::ACT_ACT_ICMA,
        DayCountConvention::THIRTY_360_US,
        DayCountConvention::THIRTY_E_360
    };

    std::vector<BondSpec> portfolio;
    portfolio.reserve(500);

    for (int i = 0; i < 500; ++i) {
        BondSpec b;
        b.id = "OOS_" + std::to_string(i);
        b.issue_date = Date(2024, 1 + (i % 12), 1 + (i % 27));
        int years = tenor_dist(rng);
        b.maturity_date = Date(2026 + years, 1 + ((i * 3) % 12), 1 + ((i * 7) % 27));
        b.face_value = Decimal::from_int(100);
        b.frequency = freqs[freq_idx_dist(rng)];
        b.coupon_rate = (b.frequency == 0)
            ? Decimal::zero()
            : Decimal::from_int(cpn_bps_dist(rng)) * Decimal::from_string("0.0001");
        b.day_count = dccs[dcc_idx_dist(rng)];
        b.credit_spread = Decimal::from_int(spread_bps_dist(rng)) * Decimal::from_string("0.0001");
        b.demand_elasticity = Decimal::from_string("-1.75");
        portfolio.push_back(b);
    }

    auto st = BatchPricingEngine::run(portfolio, curve, cal, settlement, 1);
    auto mt = BatchPricingEngine::run(portfolio, curve, cal, settlement, 4);

    bool all_bit_exact = true;
    bool all_clean_dirty_exact = true;
    bool all_ytm_roundtrip_ok = true;
    bool all_monotonic = true;
    bool all_taylor_ok = true;
    bool all_elasticity_ok = true;

    Decimal dy = Decimal::from_string("0.0010");  // 10 bps
    Decimal half = Decimal::from_string("0.5");

    for (size_t i = 0; i < portfolio.size(); ++i) {
        const auto& r = st.results[i];
        const auto& rm = mt.results[i];

        // Invariant 1: Bit-exact ST vs MT determinism
        if (r.dirty_price.raw() != rm.dirty_price.raw() ||
            r.clean_price.raw() != rm.clean_price.raw() ||
            r.ytm.raw() != rm.ytm.raw() ||
            r.modified_duration.raw() != rm.modified_duration.raw()) {
            all_bit_exact = false;
        }

        // Invariant 2: Exact Clean + Accrued == Dirty (zero tolerance on int128)
        if ((r.clean_price + r.accrued_interest) != r.dirty_price) {
            all_clean_dirty_exact = false;
        }

        auto sched = ScheduleGenerator::generate(portfolio[i], cal);

        // Invariant 3: YTM round-trip parity
        Decimal repriced = BondPricingEngine::price_from_yield(portfolio[i], sched, settlement, r.ytm);
        if ((repriced - r.dirty_price).abs() > Decimal::from_string("0.000001")) {
            all_ytm_roundtrip_ok = false;
        }

        // Invariant 4: Strict Price-Yield monotonicity P(y + dy) < P(y) < P(y - dy)
        Decimal p_up = BondPricingEngine::price_from_yield(portfolio[i], sched, settlement, r.ytm + dy);
        Decimal p_dn = BondPricingEngine::price_from_yield(portfolio[i], sched, settlement, r.ytm - dy);
        if (!(p_up < r.dirty_price && r.dirty_price < p_dn)) {
            all_monotonic = false;
        }

        // Invariant 5: Duration + Convexity 2nd-order Taylor approximation accuracy
        Decimal approx_pct = -(r.modified_duration * dy) + (half * r.convexity * dy * dy);
        Decimal approx_p = r.dirty_price * (Decimal::one() + approx_pct);
        if ((approx_p - p_up).abs() > Decimal::from_string("0.005")) {
            all_taylor_ok = false;
        }

        // Invariant 6: Elasticity sign & clearing price direction under supply shock
        if (!(r.elasticity.yield_elasticity_of_demand > Decimal::zero() &&
              r.elasticity.clearing_price_10pct_shock < r.dirty_price &&
              r.elasticity.price_impact_bps < Decimal::zero())) {
            all_elasticity_ok = false;
        }
    }

    expect_true(all_bit_exact, "Invariant 1: Bit-exact ST vs MT determinism across 500 OOS bonds");
    expect_true(all_clean_dirty_exact, "Invariant 2: Exact Clean + Accrued == Dirty across 500 OOS bonds");
    expect_true(all_ytm_roundtrip_ok, "Invariant 3: YTM round-trip accuracy < 1e-6 across 500 OOS bonds");
    expect_true(all_monotonic, "Invariant 4: Strict Price-Yield monotonicity across 500 OOS bonds");
    expect_true(all_taylor_ok, "Invariant 5: Duration-Convexity Taylor bound across 500 OOS bonds");
    expect_true(all_elasticity_ok, "Invariant 6: Elasticity sign and supply-shock clearing price invariant");
}

void test_adversarial_edge_cases() {
    HolidayCalendar cal;
    Date settlement(2026, 6, 15);

    // 1. Negative yield environment (-2.0% flat curve)
    YieldCurve neg_curve = YieldCurve::flat(Decimal::from_string("-0.02"));
    BondSpec b;
    b.id = "NEG_YIELD";
    b.issue_date = Date(2024, 6, 15);
    b.maturity_date = Date(2031, 6, 15);
    b.face_value = Decimal::from_int(100);
    b.coupon_rate = Decimal::from_string("0.01");
    b.frequency = 2;
    auto r_neg = BondPricingEngine::price_bond(b, neg_curve, cal, settlement);
    expect_true(r_neg.dirty_price > Decimal::from_int(110), "Negative yield bond trades above par");
    expect_true(r_neg.ytm < Decimal::zero(), "Negative yield solver converges to negative YTM");

    // 2. Distressed yield (+45% credit spread)
    b.credit_spread = Decimal::from_string("0.45");
    auto r_dist = BondPricingEngine::price_bond(b, YieldCurve::flat(Decimal::from_string("0.05")), cal, settlement);
    expect_true(r_dist.dirty_price > Decimal::zero() && r_dist.dirty_price < Decimal::from_int(30),
                "Distressed yield bond prices cleanly without divergence");
    expect_true(r_dist.ytm > Decimal::from_string("0.45"), "Distressed YTM solver converges above 45%");

    // 3. Settlement on adjusted maturity payment date -> zero remaining cash flows, zero price
    Date adj_mat = cal.adjust(b.maturity_date, b.bdc);
    auto r_mat = BondPricingEngine::price_bond(b, YieldCurve::flat(Decimal::from_string("0.05")), cal, adj_mat);
    expect_true(r_mat.remaining_cashflows == 0 && r_mat.dirty_price == Decimal::zero(),
                "Settlement on adjusted maturity payment date yields 0 remaining cash flows");
    // Unadjusted maturity (2031-06-15, Sunday) rolls payment to Monday 2031-06-16 -> 1 remaining cash flow
    auto r_sun = BondPricingEngine::price_bond(b, YieldCurve::flat(Decimal::from_string("0.05")), cal, b.maturity_date);
    expect_true(r_sun.remaining_cashflows == 1 && r_sun.dirty_price > Decimal::zero(),
                "Weekend maturity rolled forward retains final payment until adjusted business day");

    // 4. Leap-day (Feb 29, 2024) issue date with EOM preservation
    BondSpec leap;
    leap.id = "LEAP_EOM";
    leap.issue_date = Date(2024, 2, 29);
    leap.maturity_date = Date(2028, 2, 29);
    leap.face_value = Decimal::from_int(100);
    leap.coupon_rate = Decimal::from_string("0.06");
    leap.frequency = 2;
    leap.end_of_month = true;
    auto sched = ScheduleGenerator::generate(leap, cal);
    expect_true(sched.size() == 8, "Leap-day 4Y semi-annual schedule has exactly 8 periods");
    expect_true(sched.back().accrual_end == Date(2028, 2, 29), "Final accrual lands on leap day 2028-02-29");
}

}  // namespace

int main() {
    test_decimal_arithmetic_and_transcendentals();
    test_day_count_conventions();
    test_calendar_and_schedule_edge_cases();
    test_invariants_across_randomized_out_of_sample_bonds();
    test_adversarial_edge_cases();

    std::cout << "\n=== Verification Suite Summary ===\n"
              << "  Assertions Passed : " << g_passed << "\n"
              << "  Assertions Failed : " << g_failed << "\n";
    return (g_failed == 0) ? 0 : 1;
}
