#pragma once

#include "PriceSeries.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace risktree {

struct Position {
    std::string ticker;
    double quantity;
    double averageCost;
    std::string assetClass{};
};

struct PriceQuote {
    std::string ticker;
    double price;
};

struct PositionValuation {
    Position position;
    double currentPrice;
    double costBasis;
    double marketValue;
    double profitLoss;
    std::optional<double> returnRate;
    double weight;
    // profitLoss / total portfolio cost; contributions sum to total return.
    std::optional<double> returnContribution;
};

struct PortfolioValuation {
    std::vector<PositionValuation> positions;
    double totalCost = 0.0;
    double totalValue = 0.0;
    double profitLoss = 0.0;
    std::optional<double> returnRate;
};

// One currency, fixed positive quantities, no trades, fees, taxes or dividends.
// Rates and weights are fractions (0.1 == 10%). Zero cost => undefined return.
// Tickers are case-sensitive. All exposed collections are read-only.
class Portfolio {
public:
    Portfolio() = default;
    explicit Portfolio(std::vector<Position> positions);

    [[nodiscard]] bool empty() const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] const std::vector<Position>& positions() const noexcept;
    [[nodiscard]] const Position& at(std::size_t index) const;
    [[nodiscard]] std::optional<std::size_t> find(std::string_view ticker) const noexcept;

    void add(Position position);
    // Replacement may rename a ticker, but cannot duplicate another holding.
    // Failed mutations preserve the existing portfolio.
    void update(std::string_view ticker, Position replacement);
    void remove(std::string_view ticker);

    // All quotes are validated, including unused quotes. Duplicates and missing
    // held tickers are errors. Quote order does not matter; extras are allowed.
    [[nodiscard]] PortfolioValuation evaluate(const std::vector<PriceQuote>& quotes) const;

    // Intersection of held tickers' dates; never fill or extrapolate prices.
    // Missing ticker => error; empty series/no common dates => empty result.
    // Quantity is fixed throughout the path; average cost does not affect value.
    [[nodiscard]] std::vector<PricePoint> valueSeries(
        const std::vector<PriceSeries>& series) const;

private:
    std::vector<Position> positions_;
};

} // namespace risktree