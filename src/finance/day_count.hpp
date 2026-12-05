#pragma once

#include "../core/date.hpp"
#include "../core/decimal.hpp"

#include <stdexcept>
#include <string_view>

namespace yubi::finance {

enum class DayCountConvention {
    ACT_360,
    ACT_365F,
    ACT_ACT_ISDA,
    ACT_ACT_ICMA,
    THIRTY_360_US,
    THIRTY_E_360
};

inline DayCountConvention parse_dcc(std::string_view s) {
    if (s == "ACT/360") return DayCountConvention::ACT_360;
    if (s == "ACT/365F" || s == "ACT/365") return DayCountConvention::ACT_365F;
    if (s == "ACT/ACT_ISDA" || s == "ACT/ACT") return DayCountConvention::ACT_ACT_ISDA;
    if (s == "ACT/ACT_ICMA") return DayCountConvention::ACT_ACT_ICMA;
    if (s == "30/360_US" || s == "30/360") return DayCountConvention::THIRTY_360_US;
    if (s == "30E/360") return DayCountConvention::THIRTY_E_360;
    throw std::invalid_argument("Unknown DayCountConvention");
}

inline core::Decimal year_fraction(
    const core::Date& start,
    const core::Date& end,
    DayCountConvention dcc,
    const core::Date& ref_start = core::Date(),
    const core::Date& ref_end = core::Date(),
    int frequency = 2) {
    using core::Date;
    using core::Decimal;

    if (end < start) {
        return -year_fraction(end, start, dcc, ref_start, ref_end, frequency);
    }
    if (end == start) {
        return Decimal::zero();
    }

    int32_t actual_days = end - start;

    switch (dcc) {
        case DayCountConvention::ACT_360:
            return Decimal::from_int(actual_days) / Decimal::from_int(360);

        case DayCountConvention::ACT_365F:
            return Decimal::from_int(actual_days) / Decimal::from_int(365);

        case DayCountConvention::ACT_ACT_ISDA: {
            if (start.year() == end.year()) {
                return Decimal::from_int(actual_days) /
                       Decimal::from_int(Date::days_in_year(start.year()));
            }
            Date next_jan1(start.year() + 1, 1, 1);
            Date end_jan1(end.year(), 1, 1);

            Decimal frac = Decimal::from_int(next_jan1 - start) /
                           Decimal::from_int(Date::days_in_year(start.year()));
            int full_years = end.year() - start.year() - 1;
            if (full_years > 0) {
                frac += Decimal::from_int(full_years);
            }
            frac += Decimal::from_int(end - end_jan1) /
                    Decimal::from_int(Date::days_in_year(end.year()));
            return frac;
        }

        case DayCountConvention::ACT_ACT_ICMA: {
            int freq = (frequency > 0) ? frequency : 1;
            int32_t denom_days = 0;
            if (ref_end > ref_start) {
                denom_days = ref_end - ref_start;
            } else {
                denom_days = actual_days;
            }
            if (denom_days <= 0) {
                return Decimal::zero();
            }
            return Decimal::from_int(actual_days) /
                   (Decimal::from_int(freq) * Decimal::from_int(denom_days));
        }

        case DayCountConvention::THIRTY_360_US: {
            int d1 = start.day();
            int m1 = start.month();
            int y1 = start.year();
            int d2 = end.day();
            int m2 = end.month();
            int y2 = end.year();

            bool start_feb_eom = (m1 == 2 && start.is_end_of_month());
            bool end_feb_eom = (m2 == 2 && end.is_end_of_month());

            if (start_feb_eom && end_feb_eom) {
                d2 = 30;
            }
            if (start_feb_eom || d1 == 31) {
                d1 = 30;
            }
            if (d2 == 31 && d1 >= 30) {
                d2 = 30;
            }
            int32_t days360 = 360 * (y2 - y1) + 30 * (m2 - m1) + (d2 - d1);
            return Decimal::from_int(days360) / Decimal::from_int(360);
        }

        case DayCountConvention::THIRTY_E_360: {
            int d1 = std::min(start.day(), 30);
            int d2 = std::min(end.day(), 30);
            int32_t days360 = 360 * (end.year() - start.year()) +
                              30 * (end.month() - start.month()) + (d2 - d1);
            return Decimal::from_int(days360) / Decimal::from_int(360);
        }
    }
    throw std::invalid_argument("Unsupported DayCountConvention");
}

}  // namespace yubi::finance
