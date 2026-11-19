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
std::string number(double value) {
    std::ostringstream s;s.imbue(std::locale::classic());
    if(std::abs(value)>=1e9 || (value!=0 && std::abs(value)<0.005)) s<<std::scientific;
    else s<<std::fixed;
    s<<std::setprecision(2)<<value;return s.str();
}
ftxui::Element signedMetric(const std::string& label,double value,const std::string& suffix="") {
    using namespace ftxui;
    const auto tag=value>0 ? tr("GAIN +") : value<0 ? tr("LOSS ") : tr("FLAT ");
    return paragraph(label+tag+number(value)+suffix)|color(value<0 ? theme::loss : value>0 ? theme::gain : theme::history);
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
        paragraph(state.exampleData ? tr("SYNTHETIC EXAMPLE DATA - not real market prices") : tr("User CSV data - supplied offline"))};
    if(!state.currentValuation || !state.historical || state.valueCurve.empty()) {
        content.push_back(paragraph(tr("No holdings / no analysis available. Use Portfolio (2) to add holdings or load CSV.")));
        return vbox(std::move(content))|bgcolor(theme::card);
    }
    const auto& valuation=*state.currentValuation;const auto& history=*state.historical;
    Elements summary{
        paragraph(tr("As of ")+history.endDate+tr(" (latest common date)")),
        paragraph(tr("Total value: ")+number(valuation.totalValue)),
        paragraph(tr("Total cost: ")+number(valuation.totalCost)),
        signedMetric(tr("Total P/L: "),valuation.profitLoss),
        valuation.returnRate ? signedRate(tr("Return(cost): "),*valuation.returnRate) : paragraph(tr("Return(cost): N/A (zero cost)")),
        signedRate(tr("Period return: "),history.returnRate),
        paragraph(tr("Historical MDD: ")+number(history.risk.maxDrawdown*100)+"%"),
        paragraph(history.drawdownPeakDate+" -> "+history.drawdownTroughDate)};
    if(width>=74) {
        Elements cards;
        cards.push_back(window(text(tr("Valuation")),vbox({summary[1],summary[2]}))|flex);
        cards.push_back(window(text(tr("Performance")),vbox({summary[3],summary[4]}))|flex);
        cards.push_back(window(text(tr("Risk")),vbox({summary[6],summary[7]}))|flex);
        content.push_back(hbox(std::move(cards)));
        content.push_back(hbox({summary[0],filler(),summary[5]}));
    } else content.push_back(window(text(tr("Portfolio summary")),vbox(std::move(summary))));
    const int columns=std::clamp((width>=74 ? width-35 : width)-4,4,120),pixels=columns,rows=7;
    LineChart chart(pixels,rows);
    const double low=history.risk.minPrice,high=history.risk.maxPrice,span=high-low;
    int previousX=0,previousY=0;
    for(std::size_t i=0;i<state.valueCurve.size();++i) {
        const int x=state.valueCurve.size()==1 ? (pixels-1)/2 : static_cast<int>(std::lround(
            static_cast<double>(i)/static_cast<double>(state.valueCurve.size()-1)*(pixels-1)));
        const double relative=span>0 ? (state.valueCurve[i].close-low)/span : 0.5;
        const int y=static_cast<int>(std::lround((1-std::clamp(relative,0.0,1.0))*(rows-1)));
        if(i) chart.line(previousX,previousY,x,y,theme::history);
        if(state.valueCurve.size()==1) chart.mark(x,y,"─",theme::history);
        previousX=x;previousY=y;
    }
    auto historyPanel=window(text(tr("Historical value")),vbox({chart.render(),
        paragraph(history.startDate+" -> "+history.endDate),
        paragraph(tr("Scale: ")+number(low)+" .. "+number(high)),
        paragraph(tr("Fixed holdings; x = observation order, y = portfolio value"))}));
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
        legend.push_back(paragraph((demoClass ? tr(name) : name)+"  "+number(weight*100)+"%  "+number(slices[i].value))|color(palette[i%5]));
    }
    auto allocation=window(text(byClass ? tr("Allocation by asset class") : tr("Allocation by holding")),
        vbox({allocationRing(boundaries,palette,number(valuation.totalValue))|hcenter,vbox(std::move(legend))}));
    content.push_back(width>=74 ? hbox({allocation|size(WIDTH,EQUAL,35),historyPanel|flex}) : vbox({allocation,historyPanel}));
    Elements holdings;
    for(const auto& position:valuation.positions) {

        holdings.push_back(paragraph(position.position.ticker+tr("   Value: ")+number(position.marketValue)+tr(" | Weight: ")+number(position.weight*100)+"%"));

    }
    content.push_back(window(text(tr("Holdings / weights")),vbox(std::move(holdings))));
    content.push_back(paragraph(tr("PgUp/PgDn or Home/End scroll. Fixed quantities; no fees/taxes/dividends.")));
    return vbox(std::move(content))|bgcolor(theme::card);
}
} // namespace risktree::ui
