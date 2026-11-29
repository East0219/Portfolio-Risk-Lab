#include "RiskAnalyzer.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace risktree {

RiskAnalyzer::RiskAnalyzer(const Portfolio& portfolio, const std::vector<PriceSeries>& prices)
    : values_("PORTFOLIO", portfolio.valueSeries(prices)), tree_(values_), linear_(values_) {}

const PriceSeries& RiskAnalyzer::values() const noexcept { return values_; }
std::size_t RiskAnalyzer::size() const noexcept { return values_.size(); }
bool RiskAnalyzer::empty() const noexcept { return values_.empty(); }

std::optional<HistoricalAnalysis> RiskAnalyzer::analyze(
    std::size_t begin, std::size_t end, RiskMethod method) const {
    std::optional<RiskResult> risk;
    switch (method) {
    case RiskMethod::SegmentTree: risk = tree_.query(begin,end); break;
    case RiskMethod::Linear: risk = linear_.query(begin,end); break;
    default: throw std::invalid_argument("Unknown risk analysis method");
    }
    if (!risk) return std::nullopt;
    const auto& first = values_.at(begin);
    const auto& last = values_.at(end-1);
    const auto& peak = values_.at(risk->drawdownPeakIndex);
    const auto& trough = values_.at(risk->drawdownTroughIndex);
    const double profit = last.close - first.close;
    const double rate = profit / first.close;
    if (!std::isfinite(rate)) throw std::overflow_error("Historical return overflow");
    std::ostringstream description;
    description.imbue(std::locale::classic());
    if (risk->maxDrawdown == 0) {
        description << "No drawdown in the selected observations; reference date " << first.date;
    } else {
        description << std::setprecision(17) << "Peak " << peak.date << " (" << peak.close
                    << ") -> trough " << trough.date << " (" << trough.close << "), MDD="
                    << risk->maxDrawdown << " (fraction)";
    }
    return HistoricalAnalysis{begin, end, first.date, last.date, first.close, last.close,
        profit, rate, *risk, values_.at(risk->maxIndex).date, values_.at(risk->minIndex).date,
        peak.date, trough.date, peak.close, trough.close, description.str()};
}

std::optional<HistoricalAnalysis> RiskAnalyzer::analyzeDates(
    std::string_view first, std::string_view last, RiskMethod method) const {
    const auto range = values_.dateRange(first,last);
    return analyze(range.begin,range.end,method);
}

bool RiskAnalyzer::matchesLinear(std::size_t begin, std::size_t end) const {
    const auto a = tree_.query(begin,end), b = linear_.query(begin,end);
    if (a.has_value() != b.has_value()) return false;
    if (!a) return true;
    return a->maxPrice == b->maxPrice && a->minPrice == b->minPrice &&
        a->maxDrawdown == b->maxDrawdown && a->maxIndex == b->maxIndex &&
        a->minIndex == b->minIndex && a->drawdownPeakIndex == b->drawdownPeakIndex &&
        a->drawdownTroughIndex == b->drawdownTroughIndex;
}

std::vector<HistoricalContribution> RiskAnalyzer::contributions(const Portfolio& portfolio,
    const std::vector<PriceSeries>& history, const HistoricalAnalysis& period) {
    std::vector<HistoricalContribution> result;
    result.reserve(portfolio.size());
    for(const auto& position:portfolio.positions()) {
        const auto series=std::find_if(history.begin(),history.end(),[&](const auto& item){
            return item.ticker()==position.ticker;
        });
        if(series==history.end()) throw std::invalid_argument("Missing price series for "+position.ticker);
        const auto first=series->findDate(period.startDate), last=series->findDate(period.endDate);
        if(!first || !last) throw std::invalid_argument("No common historical dates for holdings");
        result.push_back({position.ticker,position.quantity*(series->at(*last).close-series->at(*first).close)});
    }
    return result;
}

} // namespace risktree
