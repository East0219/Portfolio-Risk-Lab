#include "ScenarioEngine.hpp"
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace risktree {
namespace {
void rateCheck(double rate) {
    if (!std::isfinite(rate) || rate <= -1)
        throw std::invalid_argument("Change rate must be finite and greater than -1");
}
void priceCheck(double price) {
    if (!std::isfinite(price) || price <= 0)
        throw std::invalid_argument("Scenario price/value must be finite and positive");
}
void dayCheck(std::size_t day) {
    if (day == 0 || day > 30) throw std::out_of_range("Editable future day must be 1..30");
}
}
ScenarioResult::ScenarioResult(Portfolio portfolio, std::vector<PriceSeries> prices)
    : portfolio_(std::move(portfolio)), prices_(std::move(prices)),
      values_("SCENARIO",portfolio_.valueSeries(prices_)), tree_(values_) {}
const std::vector<PriceSeries>& ScenarioResult::prices() const noexcept { return prices_; }
const PriceSeries& ScenarioResult::values() const noexcept { return values_; }
std::size_t ScenarioResult::tickerIndex(std::string_view ticker) const {
    for (std::size_t i=0;i<prices_.size();++i) if (prices_[i].ticker()==ticker) return i;
    throw std::invalid_argument("Unknown scenario ticker");
}
namespace {
// Shared terminal calculations for publication and mutation preflight. Risk is
// attached only by summary(), after these metrics have been validated.
ScenarioSummary terminalMetrics(const Portfolio& portfolio,
    const std::vector<PriceSeries>& prices, const PriceQuote* endpointOverride = nullptr) {
    std::vector<PriceQuote> first,last;
    for (const auto& series : prices) {
        first.push_back({series.ticker(),series.at(0).close});
        last.push_back({series.ticker(),
            endpointOverride && endpointOverride->ticker == series.ticker()
                ? endpointOverride->price : series.at(30).close});
    }
    auto before=portfolio.evaluate(first), after=portfolio.evaluate(last);
    const double change=after.totalValue-before.totalValue;
    const double rate=change/before.totalValue;
    if (!std::isfinite(rate)) throw std::overflow_error("Scenario return overflow");
    std::vector<ScenarioContribution> contributions;
    for (std::size_t i=0;i<before.positions.size();++i) {
        const double value=after.positions[i].marketValue-before.positions[i].marketValue;
        contributions.push_back({before.positions[i].position.ticker,value,value/before.totalValue});
    }
    return {std::move(before),std::move(after),change,rate,std::move(contributions),{}};
}
}
ScenarioSummary ScenarioResult::summary() const {
    auto result=terminalMetrics(portfolio_,prices_);
    result.risk=*tree_.query(0,31);
    return result;
}
void ScenarioResult::editPoint(std::string_view ticker,std::size_t day,double price) {
    dayCheck(day); priceCheck(price);
    const auto index=tickerIndex(ticker);
    double total=0;
    for (std::size_t i=0;i<prices_.size();++i) {
        const double item=portfolio_.at(i).quantity*(i==index ? price : prices_[i].at(day).close);
        priceCheck(item); total+=item; priceCheck(total);
    }
    if (day==30) {
        const PriceQuote endpoint{prices_[index].ticker(),price};
        (void)terminalMetrics(portfolio_,prices_,&endpoint);
    }
    tree_.update(day,total);
    values_.updateClose(day,total);
    prices_[index].updateClose(day,price);
}
void ScenarioResult::replacePath(std::string_view ticker, const PriceTargets& targets) {
    if (targets[0]) throw std::invalid_argument("Baseline is fixed");
    auto changed = prices_;
    auto& series = changed[tickerIndex(ticker)];
    std::size_t start = 0;
    double price = series.at(0).close;
    for (std::size_t end = 1; end < targets.size(); ++end) {
        if (!targets[end]) continue;
        priceCheck(*targets[end]);
        // Cubic Hermite with flat tangents at each user target: C1 and bounded.
        for (auto day = start + 1; day <= end; ++day) {
            const double t = double(day-start) / double(end-start);
            series.updateClose(day, std::lerp(price, *targets[end], t*t*(3-2*t)));
        }
        price = *targets[end];
        start = end;
    }
    for (auto day = start+1; day < targets.size(); ++day) series.updateClose(day, price);
    ScenarioResult next(portfolio_,std::move(changed));
    (void)next.summary();
    *this = std::move(next);
}
void ScenarioResult::applyShock(std::string_view ticker,std::size_t day,double rate) {
    dayCheck(day); rateCheck(rate);
    const auto index=tickerIndex(ticker);
    auto changed=prices_;
    for (std::size_t d=day;d<=30;++d)
        changed[index].updateClose(d,changed[index].at(d).close*(1+rate));
    ScenarioResult replacement(portfolio_,std::move(changed));
    (void)replacement.summary();
    *this=std::move(replacement);
}
ScenarioEngine::ScenarioEngine(Portfolio portfolio,const std::vector<PriceQuote>& quotes,std::string date)
    : portfolio_(std::move(portfolio)),date_(std::move(date)) {
    if (portfolio_.empty()) throw std::invalid_argument("Scenario requires nonempty holdings");
    (void)PriceSeries::synthetic("CALENDAR",date_,31,1);
    const auto valuation=portfolio_.evaluate(quotes);
    for (const auto& item : valuation.positions) baseline_.push_back({item.position.ticker,item.currentPrice});
}
ScenarioEngine::ScenarioEngine(Portfolio portfolio,const std::vector<PriceSeries>& history)
    : portfolio_(std::move(portfolio)) {
    RiskAnalyzer analyzer(portfolio_,history);
    if (analyzer.empty()) throw std::invalid_argument("Scenario requires common historical observations");
    date_=analyzer.values().at(analyzer.size()-1).date;
    (void)PriceSeries::synthetic("CALENDAR",date_,31,1);
    for (const auto& holding : portfolio_.positions())
        for (const auto& series : history)
            if (holding.ticker==series.ticker())
                baseline_.push_back({holding.ticker,series.at(*series.findDate(date_)).close});
    (void)portfolio_.evaluate(baseline_);
}
ScenarioResult ScenarioEngine::generate(ScenarioPreset preset,ScenarioPattern pattern,
                                       const std::vector<ScenarioChange>& changes) const {
    double defaultRate=0;
    switch (preset) {
    case ScenarioPreset::Optimistic: defaultRate=0.1; break;
    case ScenarioPreset::Neutral: break;
    case ScenarioPreset::Pessimistic: defaultRate=-0.2; break;
    case ScenarioPreset::Custom: break;
    default: throw std::invalid_argument("Unknown scenario preset");
    }
    if (preset!=ScenarioPreset::Custom && !changes.empty())
        throw std::invalid_argument("Ticker overrides require Custom preset");
    for (std::size_t i=0;i<changes.size();++i) {
        rateCheck(changes[i].rate);
        if (!portfolio_.find(changes[i].ticker)) throw std::invalid_argument("Unknown change ticker");
        for (std::size_t j=0;j<i;++j) if (changes[j].ticker==changes[i].ticker)
            throw std::invalid_argument("Duplicate change ticker");
    }
    const auto calendar=PriceSeries::synthetic("CALENDAR",date_,31,1);
    std::vector<PriceSeries> generated;
    for (const auto& quote : baseline_) {
        double rate=defaultRate;
        for (const auto& change : changes) if (change.ticker==quote.ticker) rate=change.rate;
        PriceSeries series(quote.ticker);
        for (std::size_t day=0;day<=30;++day) {
            const double t=static_cast<double>(day)/30;
            double factor=1;
            switch (pattern) {
            case ScenarioPattern::Trend: factor=1+t*rate; break;
            case ScenarioPattern::CrashRecovery:
                factor=day<=10 ? 1-0.3*static_cast<double>(day)/10
                    : 0.7+(0.3+rate)*static_cast<double>(day-10)/20; break;
            case ScenarioPattern::Oscillating:
                factor=1+t*rate+0.05*std::sin(6*std::numbers::pi*t); break;
            default: throw std::invalid_argument("Unknown scenario pattern");
            }
            if (day==0) factor=1;
            if (day==30) factor=1+rate;
            priceCheck(factor);
            series.append({calendar.at(day).date,quote.price*factor});
        }
        generated.push_back(std::move(series));
    }
    ScenarioResult result(portfolio_,std::move(generated));
    (void)result.summary(); // Validate terminal metrics before publishing a result.
    return result;
}
} // namespace risktree
