#include "LinearRiskCalculator.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace risktree {
namespace {
void validate(double value) {
    if (!std::isfinite(value) || value <= 0.0)
        throw std::invalid_argument("Risk values must be finite and positive");
}
}

LinearRiskCalculator::LinearRiskCalculator(std::vector<double> values)
    : values_(std::move(values)) {
    for (double value : values_) validate(value);
}

LinearRiskCalculator::LinearRiskCalculator(const PriceSeries& series) {
    values_.reserve(series.size());
    for (const auto& point : series.points()) values_.push_back(point.close);
}

std::size_t LinearRiskCalculator::size() const noexcept { return values_.size(); }
bool LinearRiskCalculator::empty() const noexcept { return values_.empty(); }
double LinearRiskCalculator::at(std::size_t index) const { return values_.at(index); }
std::size_t LinearRiskCalculator::storageBytes() const noexcept { return values_.capacity()*sizeof(double); }

void LinearRiskCalculator::update(std::size_t index, double value) {
    auto& current = values_.at(index);
    validate(value);
    current = value;
}

std::optional<RiskResult> LinearRiskCalculator::query(std::size_t begin, std::size_t end) const {
    if (begin > end) throw std::invalid_argument("Risk range is reversed");
    if (end > size()) throw std::out_of_range("Risk range exceeds data size");
    if (begin == end) return std::nullopt;
    RiskResult result{values_[begin], values_[begin], 0.0, begin, begin, begin, begin};
    for (std::size_t i = begin + 1; i < end; ++i) {
        const double value = values_[i];
        // The running peak precedes the current observation. Never divide an
        // increasing value by a tiny peak, which could overflow needlessly.
        if (value < result.maxPrice) {
            const double drawdown = 1.0 - value / result.maxPrice;
            if (drawdown > result.maxDrawdown) {
                result.maxDrawdown = drawdown;
            }
        }
        if (value > result.maxPrice) { result.maxPrice = value; result.maxIndex = i; }
        if (value < result.minPrice) { result.minPrice = value; result.minIndex = i; }
    }
    if (result.maxDrawdown > 0.0) {
        // Distinct peaks can produce the same rounded double drawdown. A
        // running maximum finds the value, but cannot identify the earliest
        // qualifying peak. Suffix minima test every peak in one reverse pass.
        double suffixMin = values_[end - 1];
        for (std::size_t i = end - 1; i > begin;) {
            --i;
            if (suffixMin < values_[i] &&
                1.0 - suffixMin / values_[i] == result.maxDrawdown)
                result.drawdownPeakIndex = i;
            if (values_[i] < suffixMin) suffixMin = values_[i];
        }
        // The earliest matching trough need not be the suffix-minimum index.
        const auto peak = result.drawdownPeakIndex;
        for (std::size_t i = peak + 1; i < end; ++i) {
            if (values_[i] < values_[peak] &&
                1.0 - values_[i] / values_[peak] == result.maxDrawdown) {
                result.drawdownTroughIndex = i;
                break;
            }
        }
    }
    return result;
}

} // namespace risktree
