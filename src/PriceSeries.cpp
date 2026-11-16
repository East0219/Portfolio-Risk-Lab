#include "PriceSeries.hpp"

#include <chrono>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace risktree {
namespace {

std::chrono::year_month_day parseDate(std::string_view date) {
    if (date.size() != 10 || date[4] != '-' || date[7] != '-') {
        throw std::invalid_argument("Date must use YYYY-MM-DD");
    }
    for (std::size_t i = 0; i < date.size(); ++i) {
        if (i != 4 && i != 7 && (date[i] < '0' || date[i] > '9')) {
            throw std::invalid_argument("Date contains non-digit characters");
        }
    }
    const int year = (date[0]-'0')*1000 + (date[1]-'0')*100
                   + (date[2]-'0')*10 + date[3]-'0';
    const unsigned month = static_cast<unsigned>((date[5]-'0')*10 + date[6]-'0');
    const unsigned day = static_cast<unsigned>((date[8]-'0')*10 + date[9]-'0');
    const std::chrono::year_month_day result{
        std::chrono::year{year}, std::chrono::month{month}, std::chrono::day{day}};
    if (year < 1 || !result.ok()) {
        throw std::invalid_argument("Invalid Gregorian calendar date");
    }
    return result;
}

void validatePrice(double price) {
    if (!std::isfinite(price) || price <= 0.0) {
        throw std::invalid_argument("Close price must be finite and positive");
    }
}

void validateTicker(std::string_view ticker) {
    if (ticker.empty() || ticker.find_first_not_of(" \t\r\n") == std::string_view::npos) {
        throw std::invalid_argument("Ticker must not be blank");
    }
}

std::string formatDate(std::chrono::year_month_day date) {
    std::string result = "0000-00-00";
    int year = static_cast<int>(date.year());
    for (int i = 3; i >= 0; --i) {
        result[static_cast<std::size_t>(i)] = static_cast<char>('0' + year % 10);
        year /= 10;
    }
    const unsigned month = static_cast<unsigned>(date.month());
    const unsigned day = static_cast<unsigned>(date.day());
    result[5] = static_cast<char>('0' + month / 10);
    result[6] = static_cast<char>('0' + month % 10);
    result[8] = static_cast<char>('0' + day / 10);
    result[9] = static_cast<char>('0' + day % 10);
    return result;
}

} // namespace

PriceSeries::PriceSeries(std::string ticker, std::vector<PricePoint> points)
    : ticker_(std::move(ticker)) {
    validateTicker(ticker_);
    points_.reserve(points.size());
    for (auto& point : points) {
        append(std::move(point));
    }
}

const std::string& PriceSeries::ticker() const noexcept { return ticker_; }
std::size_t PriceSeries::size() const noexcept { return points_.size(); }
bool PriceSeries::empty() const noexcept { return points_.empty(); }
const PricePoint& PriceSeries::at(std::size_t index) const { return points_.at(index); }
const std::vector<PricePoint>& PriceSeries::points() const noexcept { return points_; }

void PriceSeries::append(PricePoint point) {
    validateTicker(ticker_);
    (void)parseDate(point.date);
    validatePrice(point.close);
    if (!points_.empty() && point.date <= points_.back().date) {
        throw std::invalid_argument("Dates must be strictly increasing, without duplicates");
    }
    points_.push_back(std::move(point));
}

void PriceSeries::updateClose(std::size_t index, double close) {
    auto& point = points_.at(index);
    validatePrice(close);
    point.close = close;
}

std::size_t PriceSeries::lowerBound(std::string_view date) const noexcept {
    std::size_t low = 0, high = points_.size();
    while (low < high) {
        const auto middle = low + (high - low) / 2;
        if (points_[middle].date < date) low = middle + 1;
        else high = middle;
    }
    return low;
}

std::optional<std::size_t> PriceSeries::findDate(std::string_view date) const {
    (void)parseDate(date);
    const auto index = lowerBound(date);
    if (index < size() && points_[index].date == date) return index;
    return std::nullopt;
}

IndexRange PriceSeries::dateRange(std::string_view first, std::string_view last) const {
    (void)parseDate(first);
    (void)parseDate(last);
    if (first > last) throw std::invalid_argument("Date range is reversed");
    const auto begin = lowerBound(first);
    auto end = lowerBound(last);
    if (end < size() && points_[end].date == last) ++end;
    return {begin, end};
}

PriceSeries PriceSeries::synthetic(std::string ticker, std::string_view firstDate,
                                   std::size_t count, double initialPrice,
                                   std::uint32_t seed) {
    PriceSeries result{std::move(ticker)};
    const auto first = std::chrono::sys_days{parseDate(firstDate)};
    const auto last = std::chrono::sys_days{
        std::chrono::year{9999}/12/31};
    validatePrice(initialPrice);
    const auto available = static_cast<std::size_t>((last - first).count()) + 1;
    if (count > available) throw std::invalid_argument("Synthetic dates exceed year 9999");
    result.points_.reserve(count);
    double price = initialPrice;
    // Fixed unsigned arithmetic avoids implementation-specific random distributions.
    for (std::size_t i = 0; i < count; ++i) {
        if (i != 0) {
            seed = seed * 1664525u + 1013904223u;
            const int basisPoints = static_cast<int>((seed >> 16) % 401u) - 200;
            price *= 1.0 + static_cast<double>(basisPoints) / 10000.0;
        }
        const auto date = std::chrono::year_month_day{
            first + std::chrono::days{static_cast<int>(i)}};
        result.append({formatDate(date), price});
    }
    return result;
}

} // namespace risktree
