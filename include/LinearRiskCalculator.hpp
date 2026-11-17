#pragma once

#include "PriceSeries.hpp"
#include "RiskResult.hpp"

#include <optional>
#include <vector>

namespace risktree {

// Owns a snapshot of positive finite values, independent of FTXUI and tree code.
// Construction O(N), query O(end-begin), update O(1), storage O(N).
class LinearRiskCalculator {
public:
    LinearRiskCalculator() = default;
    explicit LinearRiskCalculator(std::vector<double> values);
    explicit LinearRiskCalculator(const PriceSeries& series);

    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] bool empty() const noexcept;
    [[nodiscard]] double at(std::size_t index) const;
    // Backing storage only; excludes object, allocator overhead and input data.
    [[nodiscard]] std::size_t storageBytes() const noexcept;
    // Half-open range; reversed range => invalid_argument, past size => out_of_range.
    [[nodiscard]] std::optional<RiskResult> query(std::size_t begin, std::size_t end) const;
    void update(std::size_t index, double value);

private:
    std::vector<double> values_;
};

} // namespace risktree
