#pragma once

#include "../core/decimal.hpp"

#include <algorithm>
#include <stdexcept>
#include <vector>

namespace yubi::finance {

struct CurveNode {
    core::Decimal tenor_years;  // Time in years >= 0
    core::Decimal zero_rate;    // Continuously compounded zero rate (e.g., 0.0725 = 7.25%)
};

enum class InterpolationMethod {
    LinearZeroRate,
    LogLinearDiscountFactor
};

class YieldCurve {
public:
    YieldCurve() = default;

    explicit YieldCurve(std::vector<CurveNode> nodes,
                        InterpolationMethod method = InterpolationMethod::LogLinearDiscountFactor)
        : nodes_(std::move(nodes)), method_(method) {
        if (nodes_.empty()) {
            throw std::invalid_argument("YieldCurve requires at least one node");
        }
        std::sort(nodes_.begin(), nodes_.end(),
                  [](const CurveNode& a, const CurveNode& b) {
                      return a.tenor_years < b.tenor_years;
                  });
    }

    static YieldCurve flat(core::Decimal zero_rate) {
        return YieldCurve({CurveNode{core::Decimal::from_int(1), zero_rate}},
                          InterpolationMethod::LinearZeroRate);
    }

    YieldCurve parallel_shift(core::Decimal spread_delta) const {
        std::vector<CurveNode> shifted = nodes_;
        for (auto& n : shifted) {
            n.zero_rate += spread_delta;
        }
        return YieldCurve(std::move(shifted), method_);
    }

    core::Decimal zero_rate(core::Decimal t) const {
        using core::Decimal;
        if (t <= Decimal::zero()) {
            return nodes_.front().zero_rate;
        }
        if (t <= nodes_.front().tenor_years) {
            return nodes_.front().zero_rate;
        }
        if (t >= nodes_.back().tenor_years) {
            return nodes_.back().zero_rate;
        }

        auto it = std::lower_bound(
            nodes_.begin(), nodes_.end(), t,
            [](const CurveNode& node, const Decimal& val) {
                return node.tenor_years < val;
            });

        if (it->tenor_years == t) {
            return it->zero_rate;
        }

        const CurveNode& hi = *it;
        const CurveNode& lo = *(it - 1);
        Decimal w = (t - lo.tenor_years) / (hi.tenor_years - lo.tenor_years);

        if (method_ == InterpolationMethod::LinearZeroRate) {
            return lo.zero_rate + w * (hi.zero_rate - lo.zero_rate);
        }

        // Log-linear on discount factor DF(t) = exp(-r(t) * t) => r(t)*t is linear in t
        Decimal rt_lo = lo.zero_rate * lo.tenor_years;
        Decimal rt_hi = hi.zero_rate * hi.tenor_years;
        Decimal rt = rt_lo + w * (rt_hi - rt_lo);
        return rt / t;
    }

    core::Decimal discount_factor(core::Decimal t, core::Decimal credit_spread = core::Decimal::zero()) const {
        using core::Decimal;
        if (t <= Decimal::zero()) {
            return Decimal::one();
        }
        Decimal r = zero_rate(t) + credit_spread;
        return Decimal::exp(-(r * t));
    }

    const std::vector<CurveNode>& nodes() const noexcept { return nodes_; }

private:
    std::vector<CurveNode> nodes_;
    InterpolationMethod method_ = InterpolationMethod::LogLinearDiscountFactor;
};

}  // namespace yubi::finance
