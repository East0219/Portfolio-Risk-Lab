#include "RiskAnalyzer.hpp"
#include "CsvStorage.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
namespace {
int checks=0;
void check(bool ok) { ++checks; if (!ok) throw std::runtime_error("RiskAnalyzer assertion failed"); }
void near(double a,double b) { check(std::abs(a-b)<=1e-12*(1+std::abs(b))); }
template<class E,class F> void rejects(F action) {
    ++checks; try { action(); } catch (const E&) { return; }
    throw std::runtime_error("Expected RiskAnalyzer exception");
}
}
void runRiskAnalyzerTests() {
    using namespace risktree;
    RiskAnalyzer empty;
    check(empty.empty() && empty.size()==0 && !empty.analyze(0,0));
    check(empty.matchesLinear(0,0));
    check(!empty.analyzeDates("2024-01-01","2024-01-02"));
    rejects<std::out_of_range>([&] { (void)empty.analyze(0,1); });
    Portfolio portfolio{{{"A",2,80},{"B",1,50}}};
    PriceSeries a{"A",{{"2024-01-01",100},{"2024-01-02",50},{"2024-01-04",120},{"2024-01-05",90}}};
    PriceSeries b{"B",{{"2024-01-01",100},{"2024-01-02",50},{"2024-01-03",99},{"2024-01-04",120},{"2024-01-05",90}}};
    RiskAnalyzer analyzer(portfolio,{b,a});
    check(analyzer.size()==4 && !analyzer.empty());
    const auto full=*analyzer.analyze(0,4);
    near(full.startValue,300); near(full.endValue,270); near(full.profitLoss,-30); near(full.returnRate,-0.1);
    near(full.risk.maxPrice,360); near(full.risk.minPrice,150); near(full.risk.maxDrawdown,0.5);
    check(full.maxDate=="2024-01-04" && full.minDate=="2024-01-02");
    check(full.drawdownPeakDate=="2024-01-01" && full.drawdownTroughDate=="2024-01-02");
    near(full.drawdownPeakValue,300); near(full.drawdownTroughValue,150);
    check(full.drawdownDescription.find("2024-01-01")!=std::string::npos &&
          full.drawdownDescription.find("2024-01-02")!=std::string::npos);
    for (std::size_t begin=0;begin<=analyzer.size();++begin)
        for (std::size_t end=begin;end<=analyzer.size();++end) {
            check(analyzer.matchesLinear(begin,end));
            const auto tree=analyzer.analyze(begin,end), linear=analyzer.analyze(begin,end,RiskMethod::Linear);
            check(tree.has_value()==linear.has_value());
            if (tree) {
                check(tree->drawdownDescription==linear->drawdownDescription);
                check(tree->startDate==linear->startDate && tree->endDate==linear->endDate);
                near(tree->returnRate,linear->returnRate);
            }
        }
    const auto single=*analyzer.analyzeDates("2024-01-02","2024-01-02");
    near(single.returnRate,0); near(single.risk.maxDrawdown,0);
    check(single.begin==1 && single.end==2 && single.drawdownPeakDate==single.drawdownTroughDate);
    check(single.drawdownDescription.find("No drawdown")!=std::string::npos);
    check(!analyzer.analyzeDates("2024-01-03","2024-01-03"));
    check(!analyzer.analyzeDates("2025-01-01","2025-02-01"));
    const auto partial=*analyzer.analyzeDates("2024-01-03","2024-01-05");
    check(partial.startDate=="2024-01-04" && partial.endDate=="2024-01-05");
    near(partial.risk.maxDrawdown,0.25);
    rejects<std::invalid_argument>([&] { (void)analyzer.analyze(3,1); });
    rejects<std::out_of_range>([&] { (void)analyzer.analyze(0,5); });
    rejects<std::invalid_argument>([&] { (void)analyzer.analyzeDates("2024-02-30","2024-03-01"); });
    rejects<std::invalid_argument>([&] { (void)analyzer.analyzeDates("2024-02-01","2024-01-01"); });
    rejects<std::invalid_argument>([&] { RiskAnalyzer missing(portfolio,{a}); });
    rejects<std::invalid_argument>([&] { RiskAnalyzer duplicate(portfolio,{a,b,a}); });
    rejects<std::invalid_argument>([] {
        PriceSeries wrong{"A",{{"2024-01-02",1},{"2024-01-01",2}}};
    });
    check(RiskAnalyzer(portfolio,{a,PriceSeries{"B"}}).empty());
    check(RiskAnalyzer(portfolio,{a,PriceSeries{"B",{{"2025-01-01",1}}}}).empty());
    portfolio.update("A",{"A",100,1}); a.updateClose(0,1);
    near(analyzer.values().at(0).close,300); // immutable snapshot
    Portfolio one{{{"X",1,0}}};
    const double next=std::nextafter(100.0,std::numeric_limits<double>::infinity());
    RiskAnalyzer rounded(one,{PriceSeries{"X",{{"2024-01-01",100},{"2024-01-02",next},{"2024-01-03",1}}}});
    check(rounded.analyze(0,3)->drawdownPeakDate=="2024-01-01" && rounded.matchesLinear(0,3));
    RiskAnalyzer overflow(one,{PriceSeries{"X",{{"2024-01-01",std::numeric_limits<double>::denorm_min()},
                                               {"2024-01-02",std::numeric_limits<double>::max()}}}});
    rejects<std::overflow_error>([&] { (void)overflow.analyze(0,2); });
    const auto root=std::filesystem::exists("data/sample_prices.csv") ? std::filesystem::path{"."} : std::filesystem::path{".."};
    RiskAnalyzer sample(CsvStorage::loadPortfolio(root/"data/sample_portfolio.csv"),
                        CsvStorage::loadPrices(root/"data/sample_prices.csv"));
    near(sample.values().at(0).close,3000); near(sample.values().at(2).close,2905);
    check(sample.matchesLinear(0,3));
    const auto synthetic=PriceSeries::synthetic("X","2024-01-01",64);
    RiskAnalyzer generated(one,{synthetic});
    std::mt19937 rng(7);
    for (unsigned i=0;i<1000;++i) {
        std::size_t begin=rng()%65,end=rng()%65;
        if (begin>end) { auto temp=begin;begin=end;end=temp; }
        check(generated.matchesLinear(begin,end));
        const auto result=generated.analyze(begin,end);
        check(result.has_value()==(begin!=end));
        if (result) {
            near(result->returnRate,(synthetic.at(end-1).close-synthetic.at(begin).close)/synthetic.at(begin).close);
            check(result->maxDate==synthetic.at(result->risk.maxIndex).date);
            check(result->drawdownTroughDate==synthetic.at(result->risk.drawdownTroughIndex).date);
        }
    }
    std::cout << "RiskAnalyzer: " << checks << " checks passed.\n";
}
