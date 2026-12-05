#pragma once

#include "../core/decimal.hpp"

#include <stdexcept>

namespace yubi::finance {

struct ElasticityMetrics {
    core::Decimal price_elasticity_of_demand;  // eps_d = (dQ/Q) / (dP/P) < 0
    core::Decimal yield_elasticity_of_demand;  // eps_y = (dQ/Q) / dy = -eps_d * D_mod
    core::Decimal demand_at_fair_price;        // Q(P_fair)
    core::Decimal clearing_price_10pct_shock;  // P* after +10% supply shock
    core::Decimal price_impact_bps;            // (P* - P_fair) / P_fair * 10000
    core::Decimal bid_to_cover_ratio;          // Q(P_fair) / target_supply
};

class ElasticityModel {
public:
    // Isoelastic institutional demand curve: Q(P) = Q0 * (P / P0)^eps_d
    // where eps_d < 0 captures investor price sensitivity.
    static ElasticityMetrics evaluate(
        core::Decimal fair_dirty_price,
        core::Decimal reference_price,
        core::Decimal modified_duration,
        core::Decimal base_demand_units,
        core::Decimal price_elasticity,
        core::Decimal target_supply_units) {
        using core::Decimal;

        if (fair_dirty_price <= Decimal::zero() || reference_price <= Decimal::zero()) {
            throw std::invalid_argument("ElasticityModel: prices must be positive");
        }
        if (price_elasticity >= Decimal::zero()) {
            throw std::invalid_argument("ElasticityModel: price elasticity must be negative");
        }
        if (base_demand_units <= Decimal::zero() || target_supply_units <= Decimal::zero()) {
            throw std::invalid_argument("ElasticityModel: demand and supply must be positive");
        }

        Decimal ratio = fair_dirty_price / reference_price;
        Decimal q_fair = base_demand_units * Decimal::pow(ratio, price_elasticity);

        // Yield elasticity of demand: since dP/P = -D_mod * dy,
        // eps_y = (dQ/Q) / dy = ((dQ/Q)/(dP/P)) * ((dP/P)/dy) = -eps_d * D_mod > 0
        Decimal yield_elast = -(price_elasticity * modified_duration);

        // Clearing price under a +10% supply shock:
        // Q(P*) = 1.10 * Q(P_fair) => (P* / P_fair)^eps_d = 1.10 => P* = P_fair * 1.10^(1 / eps_d)
        Decimal shock_mult = Decimal::from_string("1.10");
        Decimal inv_eps = Decimal::one() / price_elasticity;
        Decimal p_clearing = fair_dirty_price * Decimal::pow(shock_mult, inv_eps);

        Decimal impact_bps = ((p_clearing - fair_dirty_price) / fair_dirty_price) *
                             Decimal::from_int(10000);
        Decimal btc = q_fair / target_supply_units;

        ElasticityMetrics m;
        m.price_elasticity_of_demand = price_elasticity;
        m.yield_elasticity_of_demand = yield_elast;
        m.demand_at_fair_price = q_fair;
        m.clearing_price_10pct_shock = p_clearing;
        m.price_impact_bps = impact_bps;
        m.bid_to_cover_ratio = btc;
        return m;
    }

    // Exact clearing price for an arbitrary target quantity Q_target
    static core::Decimal clearing_price_for_supply(
        core::Decimal reference_price,
        core::Decimal base_demand_units,
        core::Decimal price_elasticity,
        core::Decimal target_supply_units) {
        using core::Decimal;
        if (target_supply_units <= Decimal::zero()) {
            throw std::invalid_argument("target_supply_units must be positive");
        }
        Decimal qty_ratio = target_supply_units / base_demand_units;
        Decimal inv_eps = Decimal::one() / price_elasticity;
        return reference_price * Decimal::pow(qty_ratio, inv_eps);
    }
};

}  // namespace yubi::finance
