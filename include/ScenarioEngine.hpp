#pragma once
#include "RiskAnalyzer.hpp"
#include <array>

namespace risktree {
enum class ScenarioPreset { Optimistic, Neutral, Pessimistic, Custom };
// Trend represents rising, flat or falling prices according to each change rate.
enum class ScenarioPattern { Trend, CrashRecovery, Oscillating };
using PriceTargets = std::array<std::optional<double>,31>;
struct ScenarioChange { std::string ticker; double rate; }; // fraction, > -1
struct ScenarioContribution { std::string ticker; double valueChange; double returnContribution; };
struct ScenarioSummary {
    PortfolioValuation before, after;
    double valueChange, returnRate;
    std::vector<ScenarioContribution> contributions;
    RiskResult risk; // includes day 0; indices map to values()
};

// An independently owned, editable experiment. Day 0 is immutable baseline.
class ScenarioResult {
public:
    [[nodiscard]] const std::vector<PriceSeries>& prices() const noexcept;
    [[nodiscard]] const PriceSeries& values() const noexcept;
    [[nodiscard]] ScenarioSummary summary() const;
    // Price lookup/value recalculation O(M), tree update O(log D). Day 30
    // additionally validates terminal metrics O(M^2) before any mutation.
    // No baseline or other date changes; failed validation preserves state.
    void editPoint(std::string_view ticker, std::size_t day, double price);
    // Multiply dates [day,30] by 1+rate. Transactional copy/rebuild and terminal
    // validation O(MD + M^2); failure preserves prices, values and tree.
    void replacePath(std::string_view ticker, const PriceTargets& targets);
    void applyShock(std::string_view ticker, std::size_t day, double rate);
private:
    friend class ScenarioEngine;
    ScenarioResult(Portfolio portfolio, std::vector<PriceSeries> prices);
    std::size_t tickerIndex(std::string_view ticker) const;
    Portfolio portfolio_;
    std::vector<PriceSeries> prices_;
    PriceSeries values_;
    SegmentTree tree_;
};

// What-if assumptions only, NOT statistical forecasts. Fixed holdings, single
// currency, no trades/fees/taxes/dividends. Each generate starts at the baseline.
class ScenarioEngine {
public:
    ScenarioEngine(Portfolio portfolio, const std::vector<PriceQuote>& quotes, std::string date);
    // Uses the latest common historical date; refuses empty history.
    ScenarioEngine(Portfolio portfolio, const std::vector<PriceSeries>& history);
    [[nodiscard]] ScenarioResult generate(ScenarioPreset preset,
        ScenarioPattern pattern = ScenarioPattern::Trend,
        const std::vector<ScenarioChange>& changes = {}) const;
private:
    Portfolio portfolio_;
    std::vector<PriceQuote> baseline_;
    std::string date_;
};
} // namespace risktree
