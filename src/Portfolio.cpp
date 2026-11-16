#include "Portfolio.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace risktree {
namespace {
void validateTicker(std::string_view ticker) {
    if (ticker.empty() || ticker.find_first_not_of(" \t\r\n") == std::string_view::npos)
        throw std::invalid_argument("Ticker must not be blank");
}
void positive(double value) {
    if (!std::isfinite(value) || value <= 0.0)
        throw std::invalid_argument("Quantity and price must be finite and positive");
}
void validatePosition(const Position& position) {
    validateTicker(position.ticker);
    positive(position.quantity);
    if (!std::isfinite(position.averageCost) || position.averageCost < 0.0)
        throw std::invalid_argument("Average cost must be finite and nonnegative");
}
double finite(double value) {
    if (!std::isfinite(value)) throw std::overflow_error("Portfolio arithmetic overflow");
    return value;
}
double marketValue(double quantity, double price) {
    const double value = finite(quantity * price);
    if (value <= 0.0) throw std::overflow_error("Portfolio value underflow");
    return value;
}
} // namespace

Portfolio::Portfolio(std::vector<Position> positions) {
    positions_.reserve(positions.size());
    for (auto& position : positions) add(std::move(position));
}
bool Portfolio::empty() const noexcept { return positions_.empty(); }
std::size_t Portfolio::size() const noexcept { return positions_.size(); }
const std::vector<Position>& Portfolio::positions() const noexcept { return positions_; }
const Position& Portfolio::at(std::size_t index) const { return positions_.at(index); }
std::optional<std::size_t> Portfolio::find(std::string_view ticker) const noexcept {
    for (std::size_t i = 0; i < size(); ++i)
        if (positions_[i].ticker == ticker) return i;
    return std::nullopt;
}
void Portfolio::add(Position position) {
    validatePosition(position);
    if (find(position.ticker)) throw std::invalid_argument("Duplicate holding ticker");
    positions_.push_back(std::move(position));
}
void Portfolio::update(std::string_view ticker, Position replacement) {
    const auto index = find(ticker);
    if (!index) throw std::out_of_range("Holding ticker not found");
    validatePosition(replacement);
    const auto duplicate = find(replacement.ticker);
    if (duplicate && *duplicate != *index)
        throw std::invalid_argument("Duplicate replacement ticker");
    positions_[*index] = std::move(replacement);
}
void Portfolio::remove(std::string_view ticker) {
    const auto index = find(ticker);
    if (!index) throw std::out_of_range("Holding ticker not found");
    positions_.erase(positions_.begin() + static_cast<std::ptrdiff_t>(*index));
}
PortfolioValuation Portfolio::evaluate(const std::vector<PriceQuote>& quotes) const {
    for (std::size_t i = 0; i < quotes.size(); ++i) {
        validateTicker(quotes[i].ticker);
        positive(quotes[i].price);
        for (std::size_t j = 0; j < i; ++j)
            if (quotes[j].ticker == quotes[i].ticker)
                throw std::invalid_argument("Duplicate price ticker");
    }
    PortfolioValuation result;
    result.positions.reserve(size());
    for (const auto& position : positions_) {
        const PriceQuote* quote = nullptr;
        for (const auto& candidate : quotes)
            if (candidate.ticker == position.ticker) { quote = &candidate; break; }
        if (!quote) throw std::invalid_argument("Missing price for " + position.ticker);
        const double cost = finite(position.quantity * position.averageCost);
        if (position.averageCost > 0 && cost == 0)
            throw std::overflow_error("Cost basis underflow");
        const double value = marketValue(position.quantity, quote->price);
        const double profit = finite(value - cost);
        const auto rate = cost > 0 ? std::optional<double>{finite(profit / cost)} : std::nullopt;
        result.positions.push_back({position, quote->price, cost, value, profit, rate, 0, std::nullopt});
        result.totalCost = finite(result.totalCost + cost);
        result.totalValue = finite(result.totalValue + value);
    }
    result.profitLoss = finite(result.totalValue - result.totalCost);
    if (result.totalCost > 0) result.returnRate = finite(result.profitLoss / result.totalCost);
    for (auto& position : result.positions) {
        position.weight = position.marketValue / result.totalValue;
        if (result.totalCost > 0)
            position.returnContribution = finite(position.profitLoss / result.totalCost);
    }
    return result;
}
std::vector<PricePoint> Portfolio::valueSeries(const std::vector<PriceSeries>& series) const {
    for (std::size_t i = 0; i < series.size(); ++i) {
        validateTicker(series[i].ticker());
        for (std::size_t j = 0; j < i; ++j)
            if (series[j].ticker() == series[i].ticker())
                throw std::invalid_argument("Duplicate series ticker");
    }
    std::vector<const PriceSeries*> selected;
    for (const auto& position : positions_) {
        const PriceSeries* match = nullptr;
        for (const auto& candidate : series)
            if (candidate.ticker() == position.ticker) { match = &candidate; break; }
        if (!match) throw std::invalid_argument("Missing price series for " + position.ticker);
        selected.push_back(match);
    }
    std::vector<PricePoint> result;
    if (empty()) return result;
    std::vector<std::size_t> indices(size(), 0);
    // Monotone cursors: each observation in each selected series is visited once.
    for (const auto& point : selected.front()->points()) {
        bool common = true;
        for (std::size_t i = 1; i < size(); ++i) {
            while (indices[i] < selected[i]->size() &&
                   selected[i]->at(indices[i]).date < point.date) ++indices[i];
            if (indices[i] == selected[i]->size()) return result;
            if (selected[i]->at(indices[i]).date != point.date) common = false;
        }
        if (!common) continue;
        double total = marketValue(positions_.front().quantity, point.close);
        for (std::size_t i = 1; i < size(); ++i)
            total = finite(total + marketValue(positions_[i].quantity, selected[i]->at(indices[i]).close));
        result.push_back({point.date, total});
    }
    return result;
}
} // namespace risktree