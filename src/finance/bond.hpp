#pragma once

#include "../core/calendar.hpp"
#include "../core/date.hpp"
#include "../core/decimal.hpp"
#include "day_count.hpp"

#include <string>
#include <vector>

namespace yubi::finance {

enum class StubRule {
    ShortFront,
    LongFront,
    ShortBack,
    LongBack
};

inline StubRule parse_stub_rule(std::string_view s) {
    if (s == "SHORT_FRONT") return StubRule::ShortFront;
    if (s == "LONG_FRONT") return StubRule::LongFront;
    if (s == "SHORT_BACK") return StubRule::ShortBack;
    if (s == "LONG_BACK") return StubRule::LongBack;
    throw std::invalid_argument("Unknown StubRule");
}

struct BondSpec {
    std::string id;
    core::Date issue_date;
    core::Date maturity_date;
    core::Decimal face_value = core::Decimal::from_int(100);
    core::Decimal coupon_rate = core::Decimal::zero();      // Annual rate, e.g., 0.085 for 8.5%
    int frequency = 2;                                      // 0 = Zero-coupon, 1, 2, 4, 12
    DayCountConvention day_count = DayCountConvention::ACT_ACT_ISDA;
    core::BusinessDayConvention bdc = core::BusinessDayConvention::ModifiedFollowing;
    StubRule stub_rule = StubRule::ShortFront;
    bool end_of_month = false;
    core::Decimal credit_spread = core::Decimal::zero();    // Continuous Z-spread over curve
    core::Decimal annual_amortization_pct = core::Decimal::zero();  // 0 = bullet bond
    core::Decimal step_up_bps_per_year = core::Decimal::zero();     // Optional step-up coupon
    core::Decimal base_demand_units = core::Decimal::from_int(10000);
    core::Decimal demand_elasticity = core::Decimal::from_string("-1.85");
};

struct CashFlow {
    core::Date accrual_start;
    core::Date accrual_end;
    core::Date payment_date;
    core::Decimal dcf;
    core::Decimal coupon_rate;
    core::Decimal remaining_notional;
    core::Decimal coupon_amount;
    core::Decimal principal_amount;

    core::Decimal total_amount() const noexcept {
        return coupon_amount + principal_amount;
    }
};

}  // namespace yubi::finance
