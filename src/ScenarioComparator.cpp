#include "ScenarioComparator.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace risktree {
std::vector<NamedScenario> defaultScenarios(const ScenarioEngine& engine) {
    return {{"Optimistic",engine.generate(ScenarioPreset::Optimistic)},
        {"Neutral",engine.generate(ScenarioPreset::Neutral)},
        {"Pessimistic",engine.generate(ScenarioPreset::Pessimistic)}};
}

namespace {
void sameBaseline(const PortfolioValuation& reference, const PortfolioValuation& candidate) {
    if (reference.positions.size() != candidate.positions.size())
        throw std::invalid_argument("Scenario holdings do not match");
    for (const auto& expected : reference.positions) {
        const PositionValuation* match = nullptr;
        for (const auto& actual : candidate.positions)
            if (expected.position.ticker == actual.position.ticker) { match = &actual; break; }
        if (!match || expected.position.quantity != match->position.quantity ||
            expected.position.averageCost != match->position.averageCost ||
            expected.currentPrice != match->currentPrice)
            throw std::invalid_argument("Scenario initial positions/costs/prices do not match");
    }
}
double metric(const ScenarioComparisonRow& row, ScenarioSort sort) {
    switch (sort) {
    case ScenarioSort::FinalValue: return row.summary.after.totalValue;
    case ScenarioSort::ReturnRate: return row.summary.returnRate;
    case ScenarioSort::MaxDrawdown: return row.summary.risk.maxDrawdown;
    case ScenarioSort::MaxLoss: return row.maxLossFromStart;
    case ScenarioSort::Name: return 0;
    default: throw std::invalid_argument("Unknown scenario sort field");
    }
}
}

ScenarioComparison ScenarioComparator::compare(const std::vector<NamedScenario>& scenarios,
                                               ScenarioSort sort, bool descending) {
    switch (sort) {
    case ScenarioSort::Name: case ScenarioSort::FinalValue: case ScenarioSort::ReturnRate:
    case ScenarioSort::MaxDrawdown: case ScenarioSort::MaxLoss: break;
    default: throw std::invalid_argument("Unknown scenario sort field");
    }
    ScenarioComparison report;
    if (scenarios.empty()) return report;
    const auto reference = scenarios.front().result.summary().before;
    for (const auto& point : scenarios.front().result.values().points()) report.dates.push_back(point.date);
    report.rows.reserve(scenarios.size());
    for (std::size_t i=0; i<scenarios.size(); ++i) {
        const auto& scenario = scenarios[i];
        if (scenario.name.find_first_not_of(" \t\r\n") == std::string::npos)
            throw std::invalid_argument("Scenario name must not be blank");
        for (std::size_t j=0; j<i; ++j)
            if (scenarios[j].name == scenario.name) throw std::invalid_argument("Duplicate scenario name");
        auto summary = scenario.result.summary();
        sameBaseline(reference,summary.before);
        const auto& points = scenario.result.values().points();
        if (points.size() != report.dates.size()) throw std::invalid_argument("Scenario periods differ");
        double peak = points.front().close, minValue = peak, maxDrop = 0;
        for (std::size_t day=0; day<points.size(); ++day) {
            if (points[day].date != report.dates[day]) throw std::invalid_argument("Scenario date axes differ");
            const double value = points[day].close;
            maxDrop = std::max(maxDrop,peak-value);
            peak = std::max(peak,value);
            minValue = std::min(minValue,value);
            if (!report.graphMin || value < *report.graphMin) report.graphMin = value;
            if (!report.graphMax || value > *report.graphMax) report.graphMax = value;
        }
        const double maxLoss = std::max(0.0,points.front().close-minValue);
        report.rows.push_back({scenario.name,std::move(summary),maxLoss,maxDrop,points});
    }
    const auto precedes = [sort,descending](const auto& a, const auto& b) {
        if (sort == ScenarioSort::Name) return descending ? a.name > b.name : a.name < b.name;
        const double x=metric(a,sort), y=metric(b,sort);
        if (x == y) return a.name < b.name;
        return descending ? x > y : x < y;
    };
    // Direct insertion sort: deterministic and suitable for a small scenario list.
    for (std::size_t i=1; i<report.rows.size(); ++i) {
        auto current = std::move(report.rows[i]);
        auto j=i;
        while (j>0 && precedes(current,report.rows[j-1])) {
            report.rows[j]=std::move(report.rows[j-1]); --j;
        }
        report.rows[j]=std::move(current);
    }
    return report;
}
} // namespace risktree
