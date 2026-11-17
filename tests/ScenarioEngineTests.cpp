#include "ScenarioEngine.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
namespace {
int checks=0;
void check(bool ok) { ++checks;if (!ok) throw std::runtime_error("Scenario assertion failed"); }
void near(double a,double b) { check(std::abs(a-b)<=1e-10*(1+std::abs(b))); }
template<class E,class F> void rejects(F f) { ++checks;try { f(); } catch (const E&) { return; } throw std::runtime_error("Expected scenario error"); }
void verify(const risktree::ScenarioResult& result) {
    using namespace risktree;
    const auto summary=result.summary();
    const LinearRiskCalculator linear(result.values());
    const auto risk=*linear.query(0,31);
    near(summary.risk.maxDrawdown,risk.maxDrawdown);
    check(summary.risk.drawdownPeakIndex==risk.drawdownPeakIndex && summary.risk.drawdownTroughIndex==risk.drawdownTroughIndex);
    double contribution=0,rate=0;
    for (const auto& c:summary.contributions) { contribution+=c.valueChange;rate+=c.returnContribution; }
    near(contribution,summary.valueChange);near(rate,summary.returnRate);
    for (std::size_t day=0;day<=30;++day) {
        near(result.values().at(day).close,2*result.prices()[0].at(day).close+result.prices()[1].at(day).close);
        check(result.prices()[0].at(day).date==result.values().at(day).date);
    }
}
}
void runScenarioTests() {
    using namespace risktree;
    Portfolio portfolio{{{"A",2,80},{"B",1,150}}};
    std::vector<PriceQuote> quotes{{"A",100},{"B",200}};
    ScenarioEngine engine(portfolio,quotes,"2024-02-28");
    auto up=engine.generate(ScenarioPreset::Optimistic);
    near(up.summary().before.totalValue,400);near(up.summary().after.totalValue,440);
    near(up.summary().valueChange,40);near(up.summary().returnRate,0.1);
    near(up.summary().after.profitLoss-up.summary().before.profitLoss,40);
    near(up.summary().risk.maxDrawdown,0);
    check(up.values().at(1).date=="2024-02-29" && up.values().at(30).date=="2024-03-29");
    for (const auto preset:{ScenarioPreset::Optimistic,ScenarioPreset::Neutral,ScenarioPreset::Pessimistic})
        for (const auto pattern:{ScenarioPattern::Trend,ScenarioPattern::CrashRecovery,ScenarioPattern::Oscillating}) {
            const auto result=engine.generate(preset,pattern);verify(result);
            const auto again=engine.generate(preset,pattern);
            for (std::size_t i=0;i<31;++i) check(result.values().at(i).close==again.values().at(i).close);
        }
    const auto down=engine.generate(ScenarioPreset::Pessimistic);
    near(down.summary().after.totalValue,320);near(down.summary().risk.maxDrawdown,0.2);
    const auto crash=engine.generate(ScenarioPreset::Neutral,ScenarioPattern::CrashRecovery);
    near(crash.summary().risk.maxDrawdown,0.3);near(crash.summary().after.totalValue,400);
    auto custom=engine.generate(ScenarioPreset::Custom,ScenarioPattern::Trend,{{"A",-0.2},{"B",0.1}});
    near(custom.summary().after.totalValue,380);near(custom.summary().contributions[0].valueChange,-40);
    verify(custom);
    const auto original=custom;
    custom.editPoint("A",5,20);verify(custom);
    near(custom.prices()[0].at(5).close,20);
    near(custom.prices()[0].at(6).close,original.prices()[0].at(6).close);
    near(original.prices()[0].at(5).close,100*(1-0.2*5/30));
    custom.applyShock("B",10,-0.1);verify(custom);
    near(custom.prices()[1].at(9).close,original.prices()[1].at(9).close);
    near(custom.prices()[1].at(10).close,original.prices()[1].at(10).close*0.9);
    near(custom.prices()[1].at(30).close,198);
    near(engine.generate(ScenarioPreset::Optimistic).summary().after.totalValue,440);
    portfolio.update("A",{"A",100,1});quotes[0].price=1;
    near(engine.generate(ScenarioPreset::Neutral).summary().before.totalValue,400);
    for (double bad:{-1.0,-2.0,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}) {
        rejects<std::invalid_argument>([&] { (void)engine.generate(ScenarioPreset::Custom,ScenarioPattern::Trend,{{"A",bad}}); });
        rejects<std::invalid_argument>([&] { custom.applyShock("A",1,bad); });
    }
    const double saved=custom.values().at(5).close;
    rejects<std::invalid_argument>([&] { custom.editPoint("A",5,0); });
    rejects<std::invalid_argument>([&] { custom.editPoint("A",5,std::numeric_limits<double>::max()); });
    near(custom.values().at(5).close,saved);
    rejects<std::invalid_argument>([&] { custom.applyShock("A",1,std::numeric_limits<double>::max()); });
    near(custom.values().at(5).close,saved);
    for (std::size_t day:{std::size_t{0},std::size_t{31}}) {
        rejects<std::out_of_range>([&] { custom.editPoint("A",day,1); });
        rejects<std::out_of_range>([&] { custom.applyShock("A",day,0.1); });
    }
    rejects<std::invalid_argument>([&] { custom.editPoint("MISSING",1,1); });
    rejects<std::invalid_argument>([&] { (void)engine.generate(ScenarioPreset::Custom,ScenarioPattern::Trend,{{"A",0.1},{"A",0.2}}); });
    rejects<std::invalid_argument>([&] { (void)engine.generate(ScenarioPreset::Custom,ScenarioPattern::Trend,{{"MISSING",0.1}}); });
    rejects<std::invalid_argument>([&] { (void)engine.generate(ScenarioPreset::Optimistic,ScenarioPattern::Trend,{{"A",0.1}}); });
    rejects<std::invalid_argument>([&] { ScenarioEngine bad(portfolio,std::vector<PriceQuote>{},"2024-01-01"); });
    rejects<std::invalid_argument>([&] { ScenarioEngine bad(Portfolio{},quotes,"2024-01-01"); });
    rejects<std::invalid_argument>([&] { ScenarioEngine bad(portfolio,quotes,"9999-12-31"); });
    const std::vector<PriceSeries> history{
        PriceSeries{"A",{{"2024-01-01",100},{"2024-01-02",101}}},
        PriceSeries{"B",{{"2024-01-01",200}}}};
    ScenarioEngine historical(Portfolio{{{"A",2,80},{"B",1,150}}},history);
    near(historical.generate(ScenarioPreset::Neutral).summary().before.totalValue,400);
    check(historical.generate(ScenarioPreset::Neutral).values().at(0).date=="2024-01-01");
    ScenarioEngine smallCost(Portfolio{{{"A",1,1e-308}}},
        std::vector<PriceQuote>{{"A",1}},"2024-01-01");
    auto fragile=smallCost.generate(ScenarioPreset::Neutral);
    const auto untouched=fragile;
    rejects<std::overflow_error>([&] { fragile.editPoint("A",30,2); });
    rejects<std::overflow_error>([&] { fragile.applyShock("A",30,1); });
    rejects<std::overflow_error>([&] { fragile.applyShock("A",10,1); });
    for (std::size_t day=0;day<=30;++day) {
        check(fragile.prices()[0].at(day).close==untouched.prices()[0].at(day).close);
        check(fragile.values().at(day).close==untouched.values().at(day).close);
    }
    const auto preserved=fragile.summary(), originalSummary=untouched.summary();
    check(preserved.after.returnRate==originalSummary.after.returnRate);
    check(preserved.after.totalValue==originalSummary.after.totalValue);
    check(preserved.risk.maxDrawdown==originalSummary.risk.maxDrawdown);
    // A nonterminal price of 2 is valid: only terminal return metrics matter.
    fragile.editPoint("A",15,2);
    near(fragile.summary().risk.maxDrawdown,0.5);
    fragile.editPoint("A",30,1.5);
    near(fragile.summary().after.totalValue,1.5);
    auto validShock=smallCost.generate(ScenarioPreset::Neutral);
    validShock.applyShock("A",30,0.5);
    near(validShock.summary().after.totalValue,1.5);
    std::cout << "ScenarioEngine: " << checks << " checks passed.\n";
}
