#pragma once

#include <algorithm>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace yubi::core {

class Date {
public:
    constexpr Date() noexcept : year_(1970), month_(1), day_(1), serial_(0) {}

    Date(int year, int month, int day)
        : year_(year), month_(month), day_(day), serial_(days_from_civil(year, month, day)) {
        if (month < 1 || month > 12 || day < 1 || day > days_in_month(year, month)) {
            throw std::invalid_argument("Invalid calendar date");
        }
    }

    static Date from_serial(int32_t serial) noexcept {
        int y, m, d;
        civil_from_days(serial, y, m, d);
        Date dt;
        dt.year_ = y;
        dt.month_ = m;
        dt.day_ = d;
        dt.serial_ = serial;
        return dt;
    }

    static Date parse_iso(std::string_view sv) {
        while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t')) sv.remove_prefix(1);
        while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n')) sv.remove_suffix(1);
        if (sv.size() != 10 || sv[4] != '-' || sv[7] != '-') {
            throw std::invalid_argument("Date must be YYYY-MM-DD");
        }
        int y = std::stoi(std::string(sv.substr(0, 4)));
        int m = std::stoi(std::string(sv.substr(5, 2)));
        int d = std::stoi(std::string(sv.substr(8, 2)));
        return Date(y, m, d);
    }

    constexpr int year() const noexcept { return year_; }
    constexpr int month() const noexcept { return month_; }
    constexpr int day() const noexcept { return day_; }
    constexpr int32_t serial() const noexcept { return serial_; }

    static constexpr bool is_leap_year(int y) noexcept {
        return (y % 4 == 0) && ((y % 100 != 0) || (y % 400 == 0));
    }

    static constexpr int days_in_month(int y, int m) noexcept {
        constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        if (m == 2 && is_leap_year(y)) return 29;
        return kDays[m - 1];
    }

    static constexpr int days_in_year(int y) noexcept {
        return is_leap_year(y) ? 366 : 365;
    }

    constexpr bool is_end_of_month() const noexcept {
        return day_ == days_in_month(year_, month_);
    }

    // 0 = Sunday, 1 = Monday, ..., 6 = Saturday (1970-01-01 was Thursday = 4)
    constexpr int weekday() const noexcept {
        int w = (serial_ + 4) % 7;
        return w < 0 ? w + 7 : w;
    }

    constexpr bool is_weekend() const noexcept {
        int w = weekday();
        return w == 0 || w == 6;
    }

    Date add_days(int32_t n) const noexcept {
        return from_serial(serial_ + n);
    }

    Date add_months(int months, bool preserve_eom = false) const {
        int total_months = (year_ * 12 + (month_ - 1)) + months;
        int new_y = total_months / 12;
        int new_m = total_months % 12;
        if (new_m < 0) {
            new_m += 12;
            --new_y;
        }
        new_m += 1;
        int max_d = days_in_month(new_y, new_m);
        int new_d = (preserve_eom && is_end_of_month()) ? max_d : std::min(day_, max_d);
        return Date(new_y, new_m, new_d);
    }

    constexpr int32_t operator-(const Date& o) const noexcept {
        return serial_ - o.serial_;
    }

    constexpr bool operator==(const Date& o) const noexcept { return serial_ == o.serial_; }
    constexpr bool operator!=(const Date& o) const noexcept { return serial_ != o.serial_; }
    constexpr bool operator<(const Date& o) const noexcept { return serial_ < o.serial_; }
    constexpr bool operator<=(const Date& o) const noexcept { return serial_ <= o.serial_; }
    constexpr bool operator>(const Date& o) const noexcept { return serial_ > o.serial_; }
    constexpr bool operator>=(const Date& o) const noexcept { return serial_ >= o.serial_; }

    std::string to_iso() const {
        std::ostringstream oss;
        oss << std::setw(4) << std::setfill('0') << year_ << '-'
            << std::setw(2) << std::setfill('0') << month_ << '-'
            << std::setw(2) << std::setfill('0') << day_;
        return oss.str();
    }

private:
    int year_;
    int month_;
    int day_;
    int32_t serial_;

    // Howard Hinnant's civil-to-serial algorithm (days since 1970-01-01)
    static constexpr int32_t days_from_civil(int y, int m, int d) noexcept {
        y -= m <= 2;
        const int era = (y >= 0 ? y : y - 399) / 400;
        const unsigned yoe = static_cast<unsigned>(y - era * 400);
        const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
        const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        return era * 146097 + static_cast<int32_t>(doe) - 719468;
    }

    static constexpr void civil_from_days(int32_t z, int& y, int& m, int& d) noexcept {
        z += 719468;
        const int era = (z >= 0 ? z : z - 146096) / 146097;
        const unsigned doe = static_cast<unsigned>(z - era * 146097);
        const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
        y = static_cast<int>(yoe) + era * 400;
        const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
        const unsigned mp = (5 * doy + 2) / 153;
        d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
        m = static_cast<int>(mp + (mp < 10 ? 3 : -9));
        y += (m <= 2);
    }
};

}  // namespace yubi::core
