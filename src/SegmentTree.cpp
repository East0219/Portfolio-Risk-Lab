#include "SegmentTree.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace risktree {
namespace {
void validate(double value) {
    if (!std::isfinite(value) || value <= 0)
        throw std::invalid_argument("Risk values must be finite and positive");
}
std::vector<double> prices(const PriceSeries& series) {
    std::vector<double> result;
    result.reserve(series.size());
    for (const auto& point : series.points()) result.push_back(point.close);
    return result;
}
}
double SegmentTree::drop(double peak, double trough) {
    return trough < peak ? 1.0 - trough / peak : 0.0;
}
SegmentTree::Node SegmentTree::merge(const Node& left, const Node& right) {
    if (!left.valid) return right;
    if (!right.valid) return left;
    Node result = left;
    if (right.maxPrice > left.maxPrice) {
        result.maxPrice = right.maxPrice; result.maxIndex = right.maxIndex;
    }
    if (right.minPrice < left.minPrice) {
        result.minPrice = right.minPrice; result.minIndex = right.minIndex;
    }
    result.maxDrawdown = std::max({left.maxDrawdown, right.maxDrawdown,
                                    drop(left.maxPrice, right.minPrice)});
    return result;
}
SegmentTree::SegmentTree(const std::vector<double>& values) : size_(values.size()) {
    for (double value : values) validate(value);
    if (empty()) return;
    const auto limit = nodes_.max_size() / 2;
    while (base_ < size_) {
        if (base_ > limit / 2) throw std::length_error("Segment tree too large");
        base_ *= 2;
    }
    if (base_ > limit) throw std::length_error("Segment tree too large");
    nodes_.resize(base_ * 2);
    for (std::size_t i = 0; i < size_; ++i)
        nodes_[base_ + i] = {values[i], values[i], 0, i, i, true};
    for (std::size_t i = base_; i > 1;) {
        --i;
        nodes_[i] = merge(nodes_[i*2], nodes_[i*2+1]);
    }
}
SegmentTree::SegmentTree(const PriceSeries& series) : SegmentTree(prices(series)) {}
std::size_t SegmentTree::size() const noexcept { return size_; }
bool SegmentTree::empty() const noexcept { return size_ == 0; }
std::size_t SegmentTree::storageBytes() const noexcept { return nodes_.capacity()*sizeof(Node); }
double SegmentTree::at(std::size_t index) const {
    if (index >= size_) throw std::out_of_range("Risk index exceeds data size");
    return nodes_[base_ + index].maxPrice;
}
void SegmentTree::update(std::size_t index, double value) {
    if (index >= size_) throw std::out_of_range("Risk index exceeds data size");
    validate(value);
    auto node = base_ + index;
    nodes_[node] = {value, value, 0, index, index, true};
    while (node > 1) {
        node /= 2;
        nodes_[node] = merge(nodes_[node*2], nodes_[node*2+1]);
    }
}
void SegmentTree::collect(std::size_t node, std::size_t left, std::size_t right,
                         std::size_t begin, std::size_t end, std::vector<std::size_t>& blocks) const {
    if (right <= begin || end <= left) return;
    if (begin <= left && right <= end) { blocks.push_back(node); return; }
    const auto middle = left + (right-left)/2;
    collect(node*2, left, middle, begin, end, blocks);
    collect(node*2+1, middle, right, begin, end, blocks);
}
bool SegmentTree::qualifies(const Node& node, double suffixMin, double target) {
    return node.valid && (node.maxDrawdown == target || drop(node.maxPrice, suffixMin) == target);
}
std::size_t SegmentTree::firstTrough(std::size_t node, std::size_t left, std::size_t right,
                                    std::size_t begin, std::size_t end, double peak, double target) const {
    if (right <= begin || end <= left || !nodes_[node].valid ||
        drop(peak, nodes_[node].minPrice) < target) return size_;
    if (right-left == 1) return left;
    const auto middle = left + (right-left)/2;
    const auto found = firstTrough(node*2, left, middle, begin, end, peak, target);
    if (found != size_) return found;
    return firstTrough(node*2+1, middle, right, begin, end, peak, target);
}
std::optional<RiskResult> SegmentTree::query(std::size_t begin, std::size_t end) const {
    if (begin > end) throw std::invalid_argument("Risk range is reversed");
    if (end > size_) throw std::out_of_range("Risk range exceeds data size");
    if (begin == end) return std::nullopt;
    std::vector<std::size_t> blocks;
    collect(1, 0, base_, begin, end, blocks);
    Node summary;
    for (auto block : blocks) summary = merge(summary, nodes_[block]);
    RiskResult result{summary.maxPrice, summary.minPrice, summary.maxDrawdown,
                      summary.maxIndex, summary.minIndex, begin, begin};
    if (summary.maxDrawdown == 0) return result;
    // Canonical blocks partition the query in time order. A block contains a
    // qualifying peak iff its internal MDD or its drop to a later minimum equals
    // the query MDD. Select the earliest such block without losing rounded ties.
    std::vector<double> suffix(blocks.size()+1, std::numeric_limits<double>::infinity());
    for (std::size_t i = blocks.size(); i > 0; --i)
        suffix[i-1] = std::min(suffix[i], nodes_[blocks[i-1]].minPrice);
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        auto node = blocks[i];
        double laterMin = suffix[i+1];
        if (!qualifies(nodes_[node], laterMin, summary.maxDrawdown)) continue;
        while (node < base_) {
            const auto left = node*2, right = left+1;
            const double leftSuffix = nodes_[right].valid ? std::min(laterMin, nodes_[right].minPrice) : laterMin;
            if (qualifies(nodes_[left], leftSuffix, summary.maxDrawdown)) {
                node = left; laterMin = leftSuffix;
            } else node = right;
        }
        result.drawdownPeakIndex = node-base_;
        result.drawdownTroughIndex = firstTrough(1, 0, base_, result.drawdownPeakIndex+1,
                                               end, nodes_[node].maxPrice, summary.maxDrawdown);
        break;
    }
    return result;
}
} // namespace risktree
