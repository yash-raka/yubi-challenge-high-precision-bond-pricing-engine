#pragma once

#include "../core/calendar.hpp"
#include "bond.hpp"
#include "day_count.hpp"

#include <algorithm>
#include <stdexcept>
#include <vector>

namespace yubi::finance {

class ScheduleGenerator {
public:
    static std::vector<CashFlow> generate(const BondSpec& bond,
                                          const core::HolidayCalendar& calendar) {
        using core::Date;
        using core::Decimal;

        if (bond.maturity_date <= bond.issue_date) {
            throw std::invalid_argument("Bond maturity_date must be after issue_date");
        }
        if (bond.face_value <= Decimal::zero()) {
            throw std::invalid_argument("Bond face_value must be positive");
        }

        // Zero-coupon bullet bond
        if (bond.frequency == 0) {
            CashFlow cf;
            cf.accrual_start = bond.issue_date;
            cf.accrual_end = bond.maturity_date;
            cf.payment_date = calendar.adjust(bond.maturity_date, bond.bdc);
            cf.dcf = year_fraction(bond.issue_date, bond.maturity_date, bond.day_count,
                                   bond.issue_date, bond.maturity_date, 1);
            cf.coupon_rate = Decimal::zero();
            cf.remaining_notional = bond.face_value;
            cf.coupon_amount = Decimal::zero();
            cf.principal_amount = bond.face_value;
            return {cf};
        }

        if (12 % bond.frequency != 0) {
            throw std::invalid_argument("Frequency must divide 12 (1, 2, 4, 6, 12)");
        }
        int step_months = 12 / bond.frequency;

        std::vector<Date> unadjusted;
        bool backward = (bond.stub_rule == StubRule::ShortFront || bond.stub_rule == StubRule::LongFront);

        if (backward) {
            Date cur = bond.maturity_date;
            unadjusted.push_back(cur);
            int k = 1;
            while (true) {
                Date prev = bond.maturity_date.add_months(-k * step_months, bond.end_of_month);
                if (prev <= bond.issue_date) {
                    if (prev == bond.issue_date) {
                        unadjusted.push_back(bond.issue_date);
                    } else {
                        if (bond.stub_rule == StubRule::LongFront && unadjusted.size() > 1) {
                            unadjusted.pop_back();
                        }
                        unadjusted.push_back(bond.issue_date);
                    }
                    break;
                }
                unadjusted.push_back(prev);
                ++k;
            }
            std::reverse(unadjusted.begin(), unadjusted.end());
        } else {
            Date cur = bond.issue_date;
            unadjusted.push_back(cur);
            int k = 1;
            while (true) {
                Date next = bond.issue_date.add_months(k * step_months, bond.end_of_month);
                if (next >= bond.maturity_date) {
                    if (next == bond.maturity_date) {
                        unadjusted.push_back(bond.maturity_date);
                    } else {
                        if (bond.stub_rule == StubRule::LongBack && unadjusted.size() > 1) {
                            unadjusted.pop_back();
                        }
                        unadjusted.push_back(bond.maturity_date);
                    }
                    break;
                }
                unadjusted.push_back(next);
                ++k;
            }
        }

        std::vector<CashFlow> flows;
        flows.reserve(unadjusted.size() - 1);

        Decimal remaining = bond.face_value;
        Decimal amort_per_period = Decimal::zero();
        if (bond.annual_amortization_pct > Decimal::zero()) {
            amort_per_period = (bond.face_value * bond.annual_amortization_pct) /
                               Decimal::from_int(bond.frequency);
        }
        Decimal bps_scale = Decimal::from_string("0.0001");

        for (size_t i = 0; i + 1 < unadjusted.size(); ++i) {
            const Date& start = unadjusted[i];
            const Date& end = unadjusted[i + 1];
            bool is_final = (i + 2 == unadjusted.size());

            // Reference period for ACT/ACT ICMA stub accuracy
            Date ref_start = start;
            Date ref_end = end;
            if (bond.day_count == DayCountConvention::ACT_ACT_ICMA) {
                if (i == 0 && backward) {
                    ref_start = end.add_months(-step_months, bond.end_of_month);
                } else if (is_final && !backward) {
                    ref_end = start.add_months(step_months, bond.end_of_month);
                }
            }

            Decimal dcf = year_fraction(start, end, bond.day_count, ref_start, ref_end, bond.frequency);

            // Step-up coupon adjustment based on elapsed full years since issue
            int elapsed_years = std::max(0, (start - bond.issue_date) / 365);
            Decimal eff_coupon = bond.coupon_rate +
                                 Decimal::from_int(elapsed_years) * bond.step_up_bps_per_year * bps_scale;

            CashFlow cf;
            cf.accrual_start = start;
            cf.accrual_end = end;
            cf.payment_date = calendar.adjust(end, bond.bdc);
            cf.dcf = dcf;
            cf.coupon_rate = eff_coupon;
            cf.remaining_notional = remaining;
            cf.coupon_amount = remaining * eff_coupon * dcf;

            if (is_final) {
                cf.principal_amount = remaining;
                remaining = Decimal::zero();
            } else if (amort_per_period > Decimal::zero()) {
                Decimal p = (amort_per_period < remaining) ? amort_per_period : remaining;
                cf.principal_amount = p;
                remaining -= p;
            } else {
                cf.principal_amount = Decimal::zero();
            }
            flows.push_back(cf);
        }

        return flows;
    }
};

}  // namespace yubi::finance
