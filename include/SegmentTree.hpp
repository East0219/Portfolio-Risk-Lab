#pragma once
#include "PriceSeries.hpp"
#include "RiskResult.hpp"
#include <optional>
#include <vector>

namespace risktree {
// Ordered range summaries, independent of FTXUI and the linear calculator.
// Build/storage O(N), point update/query O(log N), query scratch O(log N).
class SegmentTree {
public:
    SegmentTree() = default;
    explicit SegmentTree(const std::vector<double>& values);
    explicit SegmentTree(const PriceSeries& series);
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] bool empty() const noexcept;
    [[nodiscard]] double at(std::size_t index) const;
    // Backing storage only; excludes query scratch and allocator overhead.
    [[nodiscard]] std::size_t storageBytes() const noexcept;
    void update(std::size_t index, double value);
    // Same range, error and rounded-tie semantics as LinearRiskCalculator.
    [[nodiscard]] std::optional<RiskResult> query(std::size_t begin, std::size_t end) const;
private:
    struct Node {
        double maxPrice = 0, minPrice = 0, maxDrawdown = 0;
        std::size_t maxIndex = 0, minIndex = 0;
        bool valid = false;
    };
    static Node merge(const Node& left, const Node& right);
    static double drop(double peak, double trough);
    static bool qualifies(const Node& node, double suffixMin, double target);
    void collect(std::size_t node, std::size_t left, std::size_t right,
                 std::size_t begin, std::size_t end, std::vector<std::size_t>& blocks) const;
    std::size_t firstTrough(std::size_t node, std::size_t left, std::size_t right,
                            std::size_t begin, std::size_t end, double peak, double target) const;
    std::size_t size_ = 0, base_ = 1;
    std::vector<Node> nodes_;
};
} // namespace risktree
