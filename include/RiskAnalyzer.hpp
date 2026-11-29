#pragma once

#include "LinearRiskCalculator.hpp"
#include "Portfolio.hpp"
#include "SegmentTree.hpp"

namespace risktree {

enum class RiskMethod { SegmentTree, Linear };

struct HistoricalAnalysis {
    std::size_t begin;
    std::size_t end; // Exclusive indices into RiskAnalyzer::values().
    std::string startDate, endDate;
    double startValue, endValue, profitLoss, returnRate;
    RiskResult risk;
    std::string maxDate, minDate, drawdownPeakDate, drawdownTroughDate;
    double drawdownPeakValue, drawdownTroughValue;
    // Human-readable description of the ordered peak-to-trough movement.
    std::string drawdownDescription;
};

struct HistoricalContribution {
    std::string ticker;
    double profitLoss;
};

// Fixed quantities, one currency, no fees, taxes, trades or dividends.
// Owns a snapshot; changes to the supplied portfolio/prices do not affect it.
class RiskAnalyzer {
public:
    RiskAnalyzer() = default;
    RiskAnalyzer(const Portfolio& portfolio, const std::vector<PriceSeries>& prices);
    [[nodiscard]] const PriceSeries& values() const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] bool empty() const noexcept;
    // Matches the calculators' half-open ranges and exceptions. Empty => nullopt.
    [[nodiscard]] std::optional<HistoricalAnalysis> analyze(
        std::size_t begin, std::size_t end, RiskMethod method = RiskMethod::SegmentTree) const;
    // Inclusive calendar bounds, mapped to available common dates without filling.
    [[nodiscard]] std::optional<HistoricalAnalysis> analyzeDates(
        std::string_view first, std::string_view last,
        RiskMethod method = RiskMethod::SegmentTree) const;
    // Explicit O(K) correctness check, never hidden in the default tree query.
    [[nodiscard]] bool matchesLinear(std::size_t begin, std::size_t end) const;
    // Calculate contributions at the actual common observations of a completed query.
    [[nodiscard]] static std::vector<HistoricalContribution> contributions(
        const Portfolio&, const std::vector<PriceSeries>&, const HistoricalAnalysis&);
private:
    PriceSeries values_{"PORTFOLIO"};
    SegmentTree tree_;
    LinearRiskCalculator linear_;
};

} // namespace risktree
