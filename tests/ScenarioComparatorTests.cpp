#include "ScenarioComparator.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
namespace {
int checks=0;
void check(bool ok) { ++checks; if (!ok) throw std::runtime_error("ScenarioComparator assertion failed"); }
void near(double a,double b) { check(std::abs(a-b)<=1e-10*(1+std::abs(b))); }
template<class F> void rejects(F f) { ++checks;try { f(); } catch (const std::invalid_argument&) { return; } throw std::runtime_error("Expected comparison error"); }
void same(const risktree::ScenarioComparison& a,const risktree::ScenarioComparison& b) {
    check(a.dates==b.dates && a.graphMin==b.graphMin && a.graphMax==b.graphMax);
    check(a.rows.size()==b.rows.size());
    for (std::size_t i=0;i<a.rows.size();++i) {
        const auto& x=a.rows[i];const auto& y=b.rows[i];
        check(x.name==y.name);
        near(x.summary.after.totalValue,y.summary.after.totalValue);
        near(x.summary.after.profitLoss,y.summary.after.profitLoss);
        near(x.summary.returnRate,y.summary.returnRate);
        near(x.summary.risk.maxDrawdown,y.summary.risk.maxDrawdown);
        near(x.maxLossFromStart,y.maxLossFromStart);near(x.maxDrawdownAmount,y.maxDrawdownAmount);
        for (std::size_t d=0;d<x.curve.size();++d) check(x.curve[d].close==y.curve[d].close);
    }
}
}
void runScenarioComparatorTests() {
    using namespace risktree;
    const Portfolio p{{{"A",2,80},{"B",1,150}}};
    const std::vector<PriceQuote> quotes{{"A",100},{"B",200}};
    const ScenarioEngine engine(p,quotes,"2024-01-01");
    const auto up=engine.generate(ScenarioPreset::Optimistic);
    const auto flat=engine.generate(ScenarioPreset::Neutral);
    const auto down=engine.generate(ScenarioPreset::Pessimistic);
    auto crash=engine.generate(ScenarioPreset::Neutral,ScenarioPattern::CrashRecovery);
    const std::vector<NamedScenario> scenarios{{"up",up},{"flat",flat},{"down",down}};
    const auto report=ScenarioComparator::compare(scenarios);
    check(report.rows.size()==3 && report.dates.size()==31);
    check(report.rows[0].name=="down" && report.rows[1].name=="flat" && report.rows[2].name=="up");
    check(report.label.find("not forecasts")!=std::string::npos);
    near(*report.graphMin,320);near(*report.graphMax,440);
    const auto& row=report.rows.front();
    near(row.summary.after.totalValue,320);near(row.summary.after.profitLoss,10);
    near(row.summary.valueChange,-80);near(row.summary.returnRate,-0.2);
    near(row.summary.risk.maxDrawdown,0.2);near(row.maxLossFromStart,80);near(row.maxDrawdownAmount,80);
    near(row.summary.contributions[0].valueChange,-40);near(row.summary.contributions[1].valueChange,-40);
    const auto crashReport=ScenarioComparator::compare({{"crash",crash}});
    near(crashReport.rows[0].maxLossFromStart,120);near(crashReport.rows[0].maxDrawdownAmount,120);
    near(crashReport.rows[0].summary.valueChange,0);
    auto rally=flat;rally.editPoint("A",5,300); // total 800 then back to 400
    const auto rallyReport=ScenarioComparator::compare({{"rally",rally}});
    near(rallyReport.rows[0].maxLossFromStart,0);near(rallyReport.rows[0].maxDrawdownAmount,400);
    near(rallyReport.rows[0].summary.risk.maxDrawdown,0.5);
    for (const auto field:{ScenarioSort::Name,ScenarioSort::FinalValue,ScenarioSort::ReturnRate,ScenarioSort::MaxDrawdown,ScenarioSort::MaxLoss})
        for (bool descending:{false,true}) {
            const auto a=ScenarioComparator::compare(scenarios,field,descending);
            const auto b=ScenarioComparator::compare({{"down",down},{"up",up},{"flat",flat}},field,descending);
            same(a,b);
        }
    check(ScenarioComparator::compare(scenarios,ScenarioSort::FinalValue,true).rows[0].name=="up");
    check(ScenarioComparator::compare(scenarios,ScenarioSort::ReturnRate).rows[0].name=="down");
    check(ScenarioComparator::compare(scenarios,ScenarioSort::MaxDrawdown,true).rows[0].name=="down");
    for (bool descending:{false,true}) {
        const auto ties=ScenarioComparator::compare({{"z",flat},{"a",flat}},ScenarioSort::FinalValue,descending);
        check(ties.rows[0].name=="a");
    }
    const auto empty=ScenarioComparator::compare({});
    check(empty.rows.empty() && empty.dates.empty() && !empty.graphMin && !empty.graphMax);
    rejects([&] { (void)ScenarioComparator::compare({{"",up}}); });
    rejects([&] { (void)ScenarioComparator::compare({{" \t",up}}); });
    rejects([&] { (void)ScenarioComparator::compare({{"same",up},{"same",down}}); });
    rejects([&] { (void)ScenarioComparator::compare({},static_cast<ScenarioSort>(999)); });
    const auto differentDate=ScenarioEngine(p,quotes,"2024-01-02").generate(ScenarioPreset::Neutral);
    rejects([&] { (void)ScenarioComparator::compare({{"a",up},{"b",differentDate}}); });
    const auto differentPrice=ScenarioEngine(p,std::vector<PriceQuote>{{"A",50},{"B",300}},"2024-01-01").generate(ScenarioPreset::Neutral);
    rejects([&] { (void)ScenarioComparator::compare({{"a",up},{"b",differentPrice}}); });
    const auto differentCost=ScenarioEngine(Portfolio{{{"A",2,81},{"B",1,150}}},quotes,"2024-01-01").generate(ScenarioPreset::Neutral);
    rejects([&] { (void)ScenarioComparator::compare({{"a",up},{"b",differentCost}}); });
    const auto differentQuantity=ScenarioEngine(Portfolio{{{"A",1,80},{"B",1.5,150}}},quotes,"2024-01-01").generate(ScenarioPreset::Neutral);
    rejects([&] { (void)ScenarioComparator::compare({{"a",up},{"b",differentQuantity}}); });
    const auto differentCount=ScenarioEngine(Portfolio{{{"A",4,80}}},std::vector<PriceQuote>{{"A",100}},"2024-01-01").generate(ScenarioPreset::Neutral);
    rejects([&] { (void)ScenarioComparator::compare({{"a",up},{"b",differentCount}}); });
    const auto reversed=ScenarioEngine(Portfolio{{{"B",1,150},{"A",2,80}}},quotes,"2024-01-01").generate(ScenarioPreset::Neutral);
    check(ScenarioComparator::compare({{"a",up},{"b",reversed}}).rows.size()==2);
    crash.editPoint("A",30,1);
    near(crashReport.rows[0].summary.after.totalValue,400); // report is a snapshot
    near(crashReport.rows[0].curve[30].close,400);
    near(up.summary().after.totalValue,440);near(flat.summary().after.totalValue,400);
    same(report,ScenarioComparator::compare(scenarios));
    std::cout << "ScenarioComparator: " << checks << " checks passed.\n";
}
