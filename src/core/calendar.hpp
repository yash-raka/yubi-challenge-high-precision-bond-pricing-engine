#pragma once

#include "date.hpp"

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace yubi::core {

enum class BusinessDayConvention {
    Unadjusted,
    Following,
    ModifiedFollowing,
    Preceding,
    ModifiedPreceding
};

inline BusinessDayConvention parse_bdc(std::string_view s) {
    if (s == "UNADJUSTED") return BusinessDayConvention::Unadjusted;
    if (s == "FOLLOWING") return BusinessDayConvention::Following;
    if (s == "MODIFIED_FOLLOWING") return BusinessDayConvention::ModifiedFollowing;
    if (s == "PRECEDING") return BusinessDayConvention::Preceding;
    if (s == "MODIFIED_PRECEDING") return BusinessDayConvention::ModifiedPreceding;
    throw std::invalid_argument("Unknown BusinessDayConvention");
}

class HolidayCalendar {
public:
    HolidayCalendar() = default;

    explicit HolidayCalendar(std::vector<Date> holidays) {
        holidays_.reserve(holidays.size());
        for (const auto& d : holidays) {
            holidays_.push_back(d.serial());
        }
        std::sort(holidays_.begin(), holidays_.end());
        holidays_.erase(std::unique(holidays_.begin(), holidays_.end()), holidays_.end());
    }

    void add_holiday(const Date& d) {
        auto it = std::lower_bound(holidays_.begin(), holidays_.end(), d.serial());
        if (it == holidays_.end() || *it != d.serial()) {
            holidays_.insert(it, d.serial());
        }
    }

    bool is_holiday(const Date& d) const noexcept {
        return std::binary_search(holidays_.begin(), holidays_.end(), d.serial());
    }

    bool is_business_day(const Date& d) const noexcept {
        return !d.is_weekend() && !is_holiday(d);
    }

    Date adjust(const Date& d, BusinessDayConvention bdc) const noexcept {
        if (bdc == BusinessDayConvention::Unadjusted || is_business_day(d)) {
            return d;
        }
        if (bdc == BusinessDayConvention::Following) {
            Date cur = d;
            while (!is_business_day(cur)) cur = cur.add_days(1);
            return cur;
        }
        if (bdc == BusinessDayConvention::Preceding) {
            Date cur = d;
            while (!is_business_day(cur)) cur = cur.add_days(-1);
            return cur;
        }
        if (bdc == BusinessDayConvention::ModifiedFollowing) {
            Date cur = adjust(d, BusinessDayConvention::Following);
            if (cur.month() != d.month()) {
                return adjust(d, BusinessDayConvention::Preceding);
            }
            return cur;
        }
        // ModifiedPreceding
        Date cur = adjust(d, BusinessDayConvention::Preceding);
        if (cur.month() != d.month()) {
            return adjust(d, BusinessDayConvention::Following);
        }
        return cur;
    }

private:
    std::vector<int32_t> holidays_;
};

}  // namespace yubi::core
