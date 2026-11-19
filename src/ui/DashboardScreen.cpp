#include "Language.hpp"
#include "ui/Charts.hpp"
#include "ui/DashboardScreen.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <limits>
#include <sstream>
namespace risktree::ui {
namespace {
ftxui::Element signedMetric(const std::string& label,double value,const std::string& suffix="") {
    using namespace ftxui;
    const auto tag=value>0 ? tr("GAIN +") : value<0 ? tr("LOSS ") : tr("FLAT ");
    return paragraph(label+tag+displayNumber(value)+suffix)|color(value<0 ? theme::loss : value>0 ? theme::gain : theme::history);
}
ftxui::Element signedRate(const std::string& label,double rate) {
    if(std::abs(rate)>std::numeric_limits<double>::max()/100)
        return signedMetric(label+tr("(fraction): "),rate);
    return signedMetric(label,rate*100,"%");
}
}
ftxui::Element DashboardScreen::render(int width, bool byClass) const {
    using namespace ftxui;
    const auto& state=app_.state();
    Elements content{text(tr("Dashboard"))|bold|color(theme::history),
        paragraph(state.exampleData ? tr("SYNTHETIC EXAMPLE DATA - not real market prices") : tr("Personal portfolio data"))};
    if(!state.currentValuation || !state.historical || state.valueCurve.empty()) {
        content.push_back(paragraph(tr("No holdings / no analysis available. Use Portfolio (2) to add holdings or load CSV.")));
        return vbox(std::move(content))|bgcolor(theme::card);
    }
    const auto& valuation=*state.currentValuation;const auto& history=*state.historical;
    Elements summary{
        paragraph(tr("As of ")+history.endDate+tr(" (latest common date)")),
        paragraph(tr("Total value: ")+displayNumber(valuation.totalValue)),
        paragraph(tr("Total cost: ")+displayNumber(valuation.totalCost)),
        signedMetric(tr("Total P/L: "),valuation.profitLoss),
        valuation.returnRate ? signedRate(tr("Return(cost): "),*valuation.returnRate) : paragraph(tr("Return(cost): N/A (zero cost)")),
        signedRate(tr("Period return: "),history.returnRate),
        paragraph(tr("Historical MDD: ")+displayNumber(history.risk.maxDrawdown*100)+"%"),
        paragraph(history.drawdownPeakDate+" -> "+history.drawdownTroughDate)};
    auto card=[](std::string label,Elements metrics){
        metrics.insert(metrics.begin(),text(" "+label)|bold|color(theme::history));
        return vbox(std::move(metrics))|bgcolor(theme::paper)|flex;
    };
    if(width>=74) {
        content.push_back(hbox({card(tr("Valuation"),{summary[1]|bold,summary[2]}),text(" "),
            card(tr("Performance"),{summary[3]|bold,summary[4]}),text(" "),
            card(tr("Risk"),{summary[6]|bold,summary[7]})}));
        content.push_back(hbox({summary[0],filler(),summary[5]}));
    } else {
        content.push_back(hbox({card(tr("Valuation"),{summary[1]|bold,summary[2]}),text(" "),
            card(tr("Performance"),{summary[3],summary[4]})}));
        content.push_back(hbox({summary[6],text("  "),summary[5]}));
        content.push_back(hbox({summary[0],text("  "),summary[7]}));
    }
    const int side=width>=100 ? 32 : 25;
    const int columns=std::clamp((width>=74 ? width-side : width)-4,4,180),pixels=columns,rows=9;
    LineChart chart(pixels,rows);
    const double low=history.risk.minPrice,high=history.risk.maxPrice,span=high-low;
    std::vector<LineChart::Sample> trace;
    for(const auto& point:state.valueCurve)
        trace.push_back({span>0 ? (point.close-low)/span : 0.5,theme::history});
    chart.curve(trace,true);
    auto historyPanel=window(text(tr("Historical value")),vbox({chart.render(),
        paragraph(history.startDate+" -> "+history.endDate),
        paragraph(tr("Scale: ")+displayNumber(low)+" .. "+displayNumber(high)),
        text(tr("Period return: ")+displayNumber(history.returnRate*100)+"%")|bold}));
    struct Slice {std::string label; double value;};
    std::vector<Slice> slices;
    for(const auto& item:valuation.positions) {
        const auto label=byClass ? (item.position.assetClass.empty() ? tr("Unclassified") : item.position.assetClass) : item.position.ticker;
        auto it=std::find_if(slices.begin(),slices.end(),[&](const Slice& slice){return slice.label==label;});
        if(it==slices.end()) slices.push_back({label,item.marketValue});
        else it->value+=item.marketValue;
    }
    const std::vector<Color> palette={Color::RGB(32,66,97),Color::RGB(68,112,136),Color::RGB(137,66,51),Color::RGB(94,109,67),Color::RGB(129,91,128)};
    std::vector<double> boundaries;
    Elements legend;
    double cumulative=0;
    for(std::size_t i=0;i<slices.size();++i) {
        const double weight=slices[i].value/valuation.totalValue;
        cumulative+=weight;
        boundaries.push_back(cumulative);
        const auto& name=slices[i].label;
        const bool demoClass=byClass && state.exampleData && (name=="Equity" || name=="Bond fund");
        legend.push_back(paragraph((demoClass ? tr(name) : name)+"  "+displayNumber(weight*100)+"%  "+displayNumber(slices[i].value))|color(palette[i%5]));
    }
    auto allocation=window(text(byClass ? tr("Allocation by asset class") : tr("Allocation by holding")),
        vbox({allocationRing(boundaries,palette,displayNumber(valuation.totalValue))|hcenter,vbox(std::move(legend))}));
    content.push_back(width>=74 ? hbox({allocation|size(WIDTH,EQUAL,side),historyPanel|flex}) : vbox({historyPanel,allocation}));
    auto holdingRow=[width](std::string ticker,std::string price,std::string pnl,std::string value,std::string weight) {
        auto numeric=[](std::string label,int columns){
            return hbox({filler(),text(std::move(label))})|size(WIDTH,EQUAL,columns);
        };
        Elements cells{text(std::move(ticker))|flex};
        if(width>=74)cells.push_back(numeric(std::move(price),14));
        cells.push_back(numeric(std::move(pnl),14));
        cells.push_back(numeric(std::move(value),17));
        cells.push_back(numeric(std::move(weight),10));
        return hbox(std::move(cells));
    };
    Elements holdings{holdingRow(tr("Ticker"),tr("Close"),tr("Cost P/L"),tr("Valuation"),tr("Allocation"))|bold,separator()};
    for(const auto& p:valuation.positions)
        holdings.push_back(holdingRow(p.position.ticker,displayNumber(p.currentPrice),displayNumber(p.profitLoss),
            displayNumber(p.marketValue),displayNumber(p.weight*100)+"%"));
    content.push_back(window(text(tr("Holdings / weights")),vbox(std::move(holdings))));
    content.push_back(paragraph(tr("PgUp/PgDn or Home/End scroll. Fixed quantities; no fees/taxes/dividends.")));
    return vbox(std::move(content))|bgcolor(theme::card);
}
} // namespace risktree::ui
