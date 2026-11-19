#pragma once

#include "ScenarioEngine.hpp"

namespace risktree {

struct NamedScenario {
    std::string name;
    ScenarioResult result;
};

std::vector<NamedScenario> defaultScenarios(const ScenarioEngine& engine);

enum class ScenarioSort { Name, FinalValue, ReturnRate, MaxDrawdown, MaxLoss };

struct ScenarioComparisonRow {
    std::string name;
    // Includes final value, cost-based profit, baseline return, MDD and ticker
    // contributions. Do not confuse cost-based profit with baseline valueChange.
    ScenarioSummary summary;
    double maxLossFromStart; // max(0, initial value - minimum path value)
    double maxDrawdownAmount; // maximum earlier peak - later value, in currency
    std::vector<PricePoint> curve;
};

struct ScenarioComparison {
    std::string label = "What-if assumptions only; not forecasts or probabilities";
    std::vector<std::string> dates;
    std::vector<ScenarioComparisonRow> rows;
    // Shared raw-value graph scale, including day 0. Empty input => no scale.
    std::optional<double> graphMin, graphMax;
};

// Pure snapshot comparison with no FTXUI or scenario mutations. Exact initial
// holdings/costs/prices and complete date axes must match; ticker order may vary.
class ScenarioComparator {
public:
    // Empty/single input is allowed. Names must be unique and nonblank.
    // Default order is name ascending; numeric ties always use name ascending.
    [[nodiscard]] static ScenarioComparison compare(
        const std::vector<NamedScenario>& scenarios,
        ScenarioSort sort = ScenarioSort::Name, bool descending = false);
};

} // namespace risktree
