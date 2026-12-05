#pragma once

#include "../core/calendar.hpp"
#include "../core/date.hpp"
#include "../core/decimal.hpp"
#include "bond.hpp"
#include "elasticity.hpp"
#include "schedule.hpp"
#include "yield_curve.hpp"

#include <stdexcept>
#include <vector>

namespace yubi::finance {

struct PricingResult {
    std::string bond_id;
    core::Decimal dirty_price;
    core::Decimal accrued_interest;
    core::Decimal clean_price;
    core::Decimal ytm;                  // Periodically compounded at bond frequency (or annual for zero-coupon)
    core::Decimal macaulay_duration;    // In years
    core::Decimal modified_duration;    // In years
    core::Decimal convexity;            // In years^2
    core::Decimal dv01;                 // Dollar value of 1 bp per face value
    ElasticityMetrics elasticity;
    size_t remaining_cashflows = 0;
};

class BondPricingEngine {
public:
    static core::Decimal compute_accrued_interest(
        const BondSpec& bond,
        const std::vector<CashFlow>& schedule,
        const core::Date& settlement_date) {
        using core::Decimal;
        if (bond.frequency == 0 || settlement_date <= bond.issue_date ||
            settlement_date >= bond.maturity_date) {
            return Decimal::zero();
        }
        for (const auto& cf : schedule) {
            if (settlement_date > cf.accrual_start && settlement_date < cf.accrual_end) {
                Decimal frac = year_fraction(cf.accrual_start, settlement_date, bond.day_count,
                                             cf.accrual_start, cf.accrual_end, bond.frequency);
                return cf.remaining_notional * cf.coupon_rate * frac;
            }
            if (settlement_date == cf.accrual_start || settlement_date == cf.accrual_end) {
                return Decimal::zero();
            }
        }
        return Decimal::zero();
    }

    // Dirty price from a flat periodic yield y (compounded at freq times/year)
    static core::Decimal price_from_yield(
        const BondSpec& bond,
        const std::vector<CashFlow>& schedule,
        const core::Date& settlement_date,
        core::Decimal y) {
        using core::Decimal;

        int freq = (bond.frequency > 0) ? bond.frequency : 1;
        Decimal freq_d = Decimal::from_int(freq);
        Decimal one_plus = Decimal::one() + (y / freq_d);
        if (one_plus <= Decimal::zero()) {
            throw std::domain_error("Yield below -frequency produces non-positive discount base");
        }

        Decimal dirty = Decimal::zero();
        for (const auto& cf : schedule) {
            if (cf.payment_date <= settlement_date) continue;
            Decimal t = year_fraction(settlement_date, cf.payment_date, DayCountConvention::ACT_365F);
            Decimal periods = t * freq_d;
            Decimal df = Decimal::pow(one_plus, -periods);
            dirty += cf.total_amount() * df;
        }
        return dirty;
    }

    // Solve YTM from target dirty price using safeguarded Newton-Raphson with Brent/Bisection fallback
    static core::Decimal solve_ytm(
        const BondSpec& bond,
        const std::vector<CashFlow>& schedule,
        const core::Date& settlement_date,
        core::Decimal target_dirty_price) {
        using core::Decimal;

        if (target_dirty_price <= Decimal::zero()) {
            throw std::invalid_argument("Target dirty price must be positive");
        }

        int freq = (bond.frequency > 0) ? bond.frequency : 1;
        Decimal freq_d = Decimal::from_int(freq);
        Decimal tol = Decimal::from_string("0.0000000001");  // 1e-10
        Decimal lo = Decimal::from_string("-0.50");
        Decimal hi = Decimal::from_string("2.00");

        auto f = [&](Decimal y) -> Decimal {
            return price_from_yield(bond, schedule, settlement_date, y) - target_dirty_price;
        };

        auto f_and_df = [&](Decimal y) -> std::pair<Decimal, Decimal> {
            Decimal one_plus = Decimal::one() + (y / freq_d);
            Decimal price = Decimal::zero();
            Decimal dprice = Decimal::zero();
            for (const auto& cf : schedule) {
                if (cf.payment_date <= settlement_date) continue;
                Decimal t = year_fraction(settlement_date, cf.payment_date, DayCountConvention::ACT_365F);
                Decimal periods = t * freq_d;
                Decimal df = Decimal::pow(one_plus, -periods);
                Decimal pv = cf.total_amount() * df;
                price += pv;
                dprice -= (t * pv) / one_plus;
            }
            return {price - target_dirty_price, dprice};
        };

        // Ensure bracket contains root
        Decimal flo = f(lo);
        Decimal fhi = f(hi);
        int expand = 0;
        while (flo * fhi > Decimal::zero() && expand < 10) {
            hi = hi * Decimal::from_int(2);
            fhi = f(hi);
            ++expand;
        }

        Decimal y = bond.coupon_rate > Decimal::zero() ? bond.coupon_rate : Decimal::from_string("0.05");
        if (y <= lo || y >= hi) {
            y = (lo + hi) / Decimal::from_int(2);
        }

        for (int iter = 0; iter < 100; ++iter) {
            auto [val, deriv] = f_and_df(y);
            if (val.abs() <= tol) {
                return y;
            }

            if (val > Decimal::zero()) {
                lo = y;
            } else {
                hi = y;
            }

            Decimal next_y;
            if (deriv.abs() > Decimal::from_string("0.00000001")) {
                next_y = y - (val / deriv);
            } else {
                next_y = (lo + hi) / Decimal::from_int(2);
            }

            // Safeguard: fall back to bisection if Newton escapes bracket
            if (next_y <= lo || next_y >= hi) {
                next_y = (lo + hi) / Decimal::from_int(2);
            }
            if ((next_y - y).abs() <= tol) {
                return next_y;
            }
            y = next_y;
        }
        return y;
    }

    static PricingResult price_bond(
        const BondSpec& bond,
        const YieldCurve& curve,
        const core::HolidayCalendar& calendar,
        const core::Date& settlement_date) {
        using core::Decimal;

        std::vector<CashFlow> schedule = ScheduleGenerator::generate(bond, calendar);
        Decimal accrued = compute_accrued_interest(bond, schedule, settlement_date);

        Decimal dirty = Decimal::zero();
        size_t rem_cf = 0;

        for (const auto& cf : schedule) {
            if (cf.payment_date <= settlement_date) continue;
            ++rem_cf;
            Decimal t = year_fraction(settlement_date, cf.payment_date, DayCountConvention::ACT_365F);
            Decimal df = curve.discount_factor(t, bond.credit_spread);
            dirty += cf.total_amount() * df;
        }

        PricingResult res;
        res.bond_id = bond.id;
        res.dirty_price = dirty;
        res.accrued_interest = accrued;
        res.clean_price = dirty - accrued;
        res.remaining_cashflows = rem_cf;

        if (rem_cf == 0 || dirty <= Decimal::zero()) {
            res.ytm = Decimal::zero();
            res.macaulay_duration = Decimal::zero();
            res.modified_duration = Decimal::zero();
            res.convexity = Decimal::zero();
            res.dv01 = Decimal::zero();
            return res;
        }

        Decimal ytm = solve_ytm(bond, schedule, settlement_date, dirty);
        res.ytm = ytm;

        int freq = (bond.frequency > 0) ? bond.frequency : 1;
        Decimal freq_d = Decimal::from_int(freq);
        Decimal one_plus = Decimal::one() + (ytm / freq_d);
        Decimal one_plus_sq = one_plus * one_plus;

        Decimal weighted_t = Decimal::zero();
        Decimal conv_sum = Decimal::zero();
        Decimal pv_check = Decimal::zero();

        for (const auto& cf : schedule) {
            if (cf.payment_date <= settlement_date) continue;
            Decimal t = year_fraction(settlement_date, cf.payment_date, DayCountConvention::ACT_365F);
            Decimal periods = t * freq_d;
            Decimal df = Decimal::pow(one_plus, -periods);
            Decimal pv = cf.total_amount() * df;
            pv_check += pv;
            weighted_t += t * pv;
            conv_sum += pv * t * (t + Decimal::one() / freq_d);
        }

        res.macaulay_duration = weighted_t / pv_check;
        res.modified_duration = res.macaulay_duration / one_plus;
        res.convexity = conv_sum / (pv_check * one_plus_sq);
        res.dv01 = res.modified_duration * dirty * Decimal::from_string("0.0001");

        res.elasticity = ElasticityModel::evaluate(
            dirty,
            bond.face_value,
            res.modified_duration,
            bond.base_demand_units,
            bond.demand_elasticity,
            bond.base_demand_units);

        return res;
    }
};

}  // namespace yubi::finance
