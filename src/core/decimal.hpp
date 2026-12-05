#pragma once

#include <algorithm>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace yubi::core {

__extension__ using int128_t = __int128;
__extension__ using uint128_t = unsigned __int128;

class Decimal {
public:
    static constexpr int64_t SCALE = 1'000'000'000'000LL;  // 10^12 fixed precision
    static constexpr int SCALE_DIGITS = 12;

    constexpr Decimal() noexcept : raw_(0) {}
    constexpr explicit Decimal(int128_t raw_scaled, bool /*raw_tag*/) noexcept : raw_(raw_scaled) {}

    static constexpr Decimal from_int(int64_t v) noexcept {
        return Decimal(static_cast<int128_t>(v) * SCALE, true);
    }

    static constexpr Decimal from_raw(int128_t raw_scaled) noexcept {
        return Decimal(raw_scaled, true);
    }

    static Decimal from_double(double v) {
        if (v != v) {
            throw std::invalid_argument("Decimal: NaN input");
        }
        long double scaled = static_cast<long double>(v) * static_cast<long double>(SCALE);
        int128_t r = static_cast<int128_t>(scaled >= 0.0L ? (scaled + 0.5L) : (scaled - 0.5L));
        return Decimal(r, true);
    }

    static Decimal from_string(std::string_view sv) {
        while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t')) sv.remove_prefix(1);
        while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n')) sv.remove_suffix(1);
        if (sv.empty()) {
            throw std::invalid_argument("Decimal: empty string");
        }

        bool neg = false;
        size_t i = 0;
        if (sv[i] == '-') {
            neg = true;
            ++i;
        } else if (sv[i] == '+') {
            ++i;
        }

        int128_t int_part = 0;
        int128_t frac_part = 0;
        int frac_digits = 0;
        bool seen_dot = false;
        bool seen_digit = false;

        for (; i < sv.size(); ++i) {
            char c = sv[i];
            if (c == '.') {
                if (seen_dot) throw std::invalid_argument("Decimal: multiple decimal points");
                seen_dot = true;
                continue;
            }
            if (c < '0' || c > '9') {
                throw std::invalid_argument("Decimal: invalid character");
            }
            seen_digit = true;
            int d = c - '0';
            if (!seen_dot) {
                int_part = int_part * 10 + d;
            } else {
                if (frac_digits < SCALE_DIGITS) {
                    frac_part = frac_part * 10 + d;
                    ++frac_digits;
                } else if (frac_digits == SCALE_DIGITS && d >= 5) {
                    frac_part += 1;
                    ++frac_digits;
                }
            }
        }
        if (!seen_digit) {
            throw std::invalid_argument("Decimal: no digits");
        }
        while (frac_digits < SCALE_DIGITS) {
            frac_part *= 10;
            ++frac_digits;
        }
        int128_t total = int_part * SCALE + frac_part;
        return Decimal(neg ? -total : total, true);
    }

    constexpr int128_t raw() const noexcept { return raw_; }

    double to_double() const noexcept {
        return static_cast<double>(raw_) / static_cast<double>(SCALE);
    }

    std::string to_string(int precision = 6) const {
        int128_t v = raw_;
        bool neg = v < 0;
        if (neg) v = -v;

        int128_t factor = 1;
        int shift = SCALE_DIGITS - precision;
        if (shift > 0) {
            for (int i = 0; i < shift; ++i) factor *= 10;
            int128_t q = v / factor;
            int128_t r = v % factor;
            int128_t half = factor / 2;
            if (r > half || (r == half && (q % 2 != 0))) {
                q += 1;
            }
            v = q * factor;
        }

        int128_t whole = v / SCALE;
        int128_t frac = v % SCALE;

        std::string whole_str;
        if (whole == 0) {
            whole_str = "0";
        } else {
            while (whole > 0) {
                whole_str.push_back(static_cast<char>('0' + static_cast<int>(whole % 10)));
                whole /= 10;
            }
            std::reverse(whole_str.begin(), whole_str.end());
        }

        std::ostringstream oss;
        if (neg && v != 0) oss << '-';
        oss << whole_str;
        if (precision > 0) {
            oss << '.';
            int128_t display_frac = frac;
            if (shift > 0) {
                display_frac /= factor;
            } else if (shift < 0) {
                for (int i = 0; i < -shift; ++i) display_frac *= 10;
            }
            oss << std::setw(precision) << std::setfill('0') << static_cast<int64_t>(display_frac);
        }
        return oss.str();
    }

    constexpr Decimal operator-() const noexcept { return Decimal(-raw_, true); }
    constexpr Decimal abs() const noexcept { return Decimal(raw_ < 0 ? -raw_ : raw_, true); }

    constexpr Decimal operator+(const Decimal& o) const noexcept { return Decimal(raw_ + o.raw_, true); }
    constexpr Decimal operator-(const Decimal& o) const noexcept { return Decimal(raw_ - o.raw_, true); }

    Decimal& operator+=(const Decimal& o) noexcept { raw_ += o.raw_; return *this; }
    Decimal& operator-=(const Decimal& o) noexcept { raw_ -= o.raw_; return *this; }

    Decimal operator*(const Decimal& o) const noexcept {
        return Decimal(mul_scaled(raw_, o.raw_), true);
    }

    Decimal operator/(const Decimal& o) const {
        if (o.raw_ == 0) throw std::domain_error("Decimal: division by zero");
        return Decimal(div_scaled(raw_, o.raw_), true);
    }

    Decimal& operator*=(const Decimal& o) noexcept { raw_ = mul_scaled(raw_, o.raw_); return *this; }
    Decimal& operator/=(const Decimal& o) {
        if (o.raw_ == 0) throw std::domain_error("Decimal: division by zero");
        raw_ = div_scaled(raw_, o.raw_);
        return *this;
    }

    constexpr bool operator==(const Decimal& o) const noexcept { return raw_ == o.raw_; }
    constexpr bool operator!=(const Decimal& o) const noexcept { return raw_ != o.raw_; }
    constexpr bool operator<(const Decimal& o) const noexcept { return raw_ < o.raw_; }
    constexpr bool operator<=(const Decimal& o) const noexcept { return raw_ <= o.raw_; }
    constexpr bool operator>(const Decimal& o) const noexcept { return raw_ > o.raw_; }
    constexpr bool operator>=(const Decimal& o) const noexcept { return raw_ >= o.raw_; }

    static constexpr Decimal zero() noexcept { return Decimal(0, true); }
    static constexpr Decimal one() noexcept { return Decimal(SCALE, true); }

    // Deterministic cross-platform exp(x) using pure integer fixed-point math.
    // Range reduction: x = k * ln(2) + r, |r| <= ln(2)/2, then 16-term Taylor series.
    static Decimal exp(const Decimal& x) {
        // ln(2) * 10^12 = 693147180559.9453 -> 693147180560
        constexpr int128_t LN2_RAW = 693'147'180'560LL;
        if (x.raw_ == 0) return one();
        if (x.raw_ > static_cast<int128_t>(40) * SCALE) {
            throw std::overflow_error("Decimal::exp overflow");
        }
        if (x.raw_ < static_cast<int128_t>(-40) * SCALE) {
            return zero();
        }

        int64_t k = static_cast<int64_t>((x.raw_ + (x.raw_ >= 0 ? LN2_RAW / 2 : -LN2_RAW / 2)) / LN2_RAW);
        int128_t r = x.raw_ - static_cast<int128_t>(k) * LN2_RAW;

        // Evaluate sum_{n=0}^{16} r^n / n! using 10^18 internal precision to prevent truncation drift.
        constexpr int128_t INTERNAL_EXTRA = 1'000'000LL;  // 10^6 -> total scale 10^18
        constexpr int128_t INTERNAL_SCALE = static_cast<int128_t>(SCALE) * INTERNAL_EXTRA;

        int128_t r_ext = r * INTERNAL_EXTRA;
        int128_t term = INTERNAL_SCALE;
        int128_t sum = INTERNAL_SCALE;

        for (int n = 1; n <= 18; ++n) {
            // term = term * r_ext / INTERNAL_SCALE / n
            // Split to avoid 128-bit overflow: term ~ 10^18, r_ext ~ 3.5e17 -> product ~ 3.5e35 < 1.7e38
            term = (term * r_ext) / INTERNAL_SCALE;
            term /= n;
            sum += term;
            if (term == 0) break;
        }

        // Convert back to 10^12 scale with rounding
        int128_t res = (sum + INTERNAL_EXTRA / 2) / INTERNAL_EXTRA;

        if (k > 0) {
            res <<= k;
        } else if (k < 0) {
            int shift = static_cast<int>(-k);
            if (shift >= 120) return zero();
            int128_t half = static_cast<int128_t>(1) << (shift - 1);
            res = (res + half) >> shift;
        }
        return Decimal(res, true);
    }

    // Deterministic cross-platform ln(x) for x > 0.
    // Range reduction: x = 2^k * m with m in [0.75, 1.5], then atanh series:
    // ln(m) = 2 * (u + u^3/3 + u^5/5 + ...), u = (m - 1) / (m + 1), |u| <= 1/5.
    static Decimal ln(const Decimal& x) {
        if (x.raw_ <= 0) {
            throw std::domain_error("Decimal::ln requires positive input");
        }
        constexpr int128_t LN2_EXT = 693'147'180'559'945'309LL;  // ln(2) * 10^18
        constexpr int128_t EXTRA = 1'000'000LL;
        constexpr int128_t EXT_SCALE = static_cast<int128_t>(SCALE) * EXTRA;

        int128_t m = x.raw_ * EXTRA;
        int64_t k = 0;

        constexpr int128_t HI = EXT_SCALE * 3 / 2;   // 1.5
        constexpr int128_t LO = EXT_SCALE * 3 / 4;   // 0.75

        while (m > HI) {
            m >>= 1;
            ++k;
        }
        while (m < LO) {
            m <<= 1;
            --k;
        }

        int128_t num = m - EXT_SCALE;
        int128_t den = m + EXT_SCALE;
        // u = num / den in 10^18 scale
        int128_t u = (num * EXT_SCALE) / den;
        int128_t u2 = (u * u) / EXT_SCALE;

        int128_t term = u;
        int128_t sum = u;
        for (int n = 3; n <= 35; n += 2) {
            term = (term * u2) / EXT_SCALE;
            int128_t add = term / n;
            sum += add;
            if (add == 0) break;
        }

        int128_t total_ext = 2 * sum + static_cast<int128_t>(k) * LN2_EXT;
        int128_t res = (total_ext >= 0) ? (total_ext + EXTRA / 2) / EXTRA : (total_ext - EXTRA / 2) / EXTRA;
        return Decimal(res, true);
    }

    static Decimal pow(const Decimal& base, const Decimal& exponent) {
        if (exponent.raw_ == 0) return one();
        if (base.raw_ == 0) {
            if (exponent.raw_ < 0) throw std::domain_error("Decimal::pow 0 to negative power");
            return zero();
        }
        if (base.raw_ < 0) {
            throw std::domain_error("Decimal::pow negative base");
        }
        return exp(exponent * ln(base));
    }

private:
    int128_t raw_;

    static int128_t mul_scaled(int128_t a, int128_t b) noexcept {
        bool neg = (a < 0) ^ (b < 0);
        uint128_t ua = static_cast<uint128_t>(a < 0 ? -a : a);
        uint128_t ub = static_cast<uint128_t>(b < 0 ? -b : b);

        // Split into quotient and remainder by SCALE to avoid 128-bit overflow on large operands
        uint128_t a_hi = ua / SCALE;
        uint128_t a_lo = ua % SCALE;
        uint128_t b_hi = ub / SCALE;
        uint128_t b_lo = ub % SCALE;

        uint128_t lo_prod = a_lo * b_lo;
        uint128_t q = lo_prod / SCALE;
        uint128_t r = lo_prod % SCALE;
        constexpr uint128_t HALF = SCALE / 2;
        if (r > HALF || (r == HALF && (q & 1U))) {
            ++q;
        }

        uint128_t res = (a_hi * b_hi) * SCALE + a_hi * b_lo + a_lo * b_hi + q;
        return neg ? -static_cast<int128_t>(res) : static_cast<int128_t>(res);
    }

    static int128_t div_scaled(int128_t a, int128_t b) noexcept {
        bool neg = (a < 0) ^ (b < 0);
        uint128_t ua = static_cast<uint128_t>(a < 0 ? -a : a);
        uint128_t ub = static_cast<uint128_t>(b < 0 ? -b : b);

        // Compute (ua * SCALE) / ub without overflowing 128 bits:
        // ua = q0 * ub + r0 => ua * SCALE / ub = q0 * SCALE + (r0 * SCALE) / ub
        uint128_t q0 = ua / ub;
        uint128_t r0 = ua % ub;

        uint128_t scaled_r0 = r0 * SCALE;
        uint128_t q1 = scaled_r0 / ub;
        uint128_t rem = scaled_r0 % ub;

        uint128_t res = q0 * SCALE + q1;
        uint128_t doubled_rem = rem * 2;
        if (doubled_rem > ub || (doubled_rem == ub && (res & 1U))) {
            ++res;
        }
        return neg ? -static_cast<int128_t>(res) : static_cast<int128_t>(res);
    }
};

}  // namespace yubi::core
