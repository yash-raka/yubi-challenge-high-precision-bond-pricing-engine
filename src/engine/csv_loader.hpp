#pragma once

#include "../core/calendar.hpp"
#include "../core/date.hpp"
#include "../core/decimal.hpp"
#include "../finance/bond.hpp"
#include "../finance/day_count.hpp"
#include "../finance/yield_curve.hpp"

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace yubi::engine {

class CsvLoader {
public:
    static core::HolidayCalendar load_holidays(const std::string& path) {
        std::ifstream file(path);
        if (!file.is_open()) {
            throw std::runtime_error("Failed to open holidays file: " + path);
        }
        std::vector<core::Date> dates;
        std::string line;
        bool header = true;
        while (std::getline(file, line)) {
            if (header) { header = false; continue; }
            auto cols = split(line);
            if (cols.empty() || cols[0].empty()) continue;
            dates.push_back(core::Date::parse_iso(cols[0]));
        }
        return core::HolidayCalendar(std::move(dates));
    }

    static finance::YieldCurve load_yield_curve(const std::string& path) {
        std::ifstream file(path);
        if (!file.is_open()) {
            throw std::runtime_error("Failed to open yield curve file: " + path);
        }
        std::vector<finance::CurveNode> nodes;
        std::string line;
        bool header = true;
        while (std::getline(file, line)) {
            if (header) { header = false; continue; }
            auto cols = split(line);
            if (cols.size() < 2 || cols[0].empty()) continue;
            finance::CurveNode node;
            node.tenor_years = core::Decimal::from_string(cols[0]);
            node.zero_rate = core::Decimal::from_string(cols[1]);
            nodes.push_back(node);
        }
        return finance::YieldCurve(std::move(nodes),
                                   finance::InterpolationMethod::LogLinearDiscountFactor);
    }

    static std::vector<finance::BondSpec> load_bonds(const std::string& path) {
        std::ifstream file(path);
        if (!file.is_open()) {
            throw std::runtime_error("Failed to open bonds file: " + path);
        }
        std::vector<finance::BondSpec> bonds;
        std::string line;
        bool header = true;
        while (std::getline(file, line)) {
            if (header) { header = false; continue; }
            auto c = split(line);
            if (c.size() < 15 || c[0].empty()) continue;

            finance::BondSpec b;
            b.id = c[0];
            b.issue_date = core::Date::parse_iso(c[1]);
            b.maturity_date = core::Date::parse_iso(c[2]);
            b.face_value = core::Decimal::from_string(c[3]);
            b.coupon_rate = core::Decimal::from_string(c[4]);
            b.frequency = std::stoi(c[5]);
            b.day_count = finance::parse_dcc(c[6]);
            b.bdc = core::parse_bdc(c[7]);
            b.stub_rule = finance::parse_stub_rule(c[8]);
            b.end_of_month = (c[9] == "1" || c[9] == "true" || c[9] == "TRUE");
            b.credit_spread = core::Decimal::from_string(c[10]);
            b.annual_amortization_pct = core::Decimal::from_string(c[11]);
            b.step_up_bps_per_year = core::Decimal::from_string(c[12]);
            b.base_demand_units = core::Decimal::from_string(c[13]);
            b.demand_elasticity = core::Decimal::from_string(c[14]);
            bonds.push_back(std::move(b));
        }
        return bonds;
    }

private:
    static std::vector<std::string> split(const std::string& line) {
        std::vector<std::string> out;
        std::stringstream ss(line);
        std::string item;
        while (std::getline(ss, item, ',')) {
            while (!item.empty() && (item.back() == '\r' || item.back() == '\n' || item.back() == ' ')) {
                item.pop_back();
            }
            while (!item.empty() && item.front() == ' ') {
                item.erase(item.begin());
            }
            out.push_back(item);
        }
        return out;
    }
};

}  // namespace yubi::engine
