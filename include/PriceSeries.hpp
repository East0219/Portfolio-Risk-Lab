#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace risktree {

struct PricePoint {
    std::string date; // Gregorian YYYY-MM-DD, years 0001..9999.
    double close;
};

struct IndexRange {
    std::size_t begin;
    std::size_t end; // Exclusive; begin == end means no matching dates.
};

// Owns one ticker's strictly increasing daily prices; no UI dependencies.
class PriceSeries {
public:
    PriceSeries() = default;
    explicit PriceSeries(std::string ticker, std::vector<PricePoint> points = {});

    [[nodiscard]] const std::string& ticker() const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] bool empty() const noexcept;
    [[nodiscard]] const PricePoint& at(std::size_t index) const;
    [[nodiscard]] const std::vector<PricePoint>& points() const noexcept;

    // Only append in chronological order. Validation failure preserves state.
    void append(PricePoint point);
    void updateClose(std::size_t index, double close);
    [[nodiscard]] std::optional<std::size_t> findDate(std::string_view date) const;
    // Inclusive date bounds mapped to a half-open index range.
    [[nodiscard]] IndexRange dateRange(std::string_view first,
                                       std::string_view last) const;

    // Synthetic calendar-day data, not a forecast or historical market data.
    [[nodiscard]] static PriceSeries synthetic(
        std::string ticker, std::string_view firstDate, std::size_t count,
        double initialPrice = 100.0, std::uint32_t seed = 42);

private:
    [[nodiscard]] std::size_t lowerBound(std::string_view date) const noexcept;
    std::string ticker_;
    std::vector<PricePoint> points_;
};

} // namespace risktree
