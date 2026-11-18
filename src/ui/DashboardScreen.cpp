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
    const auto tag=value>0 ? "GAIN +" : value<0 ? "LOSS " : "FLAT ";
    return paragraph(label+tag+number(value)+suffix)|color(value<0 ? Color::Red : value>0 ? Color::Green : Color::RGB(42,76,105));
}
ftxui::Element signedRate(const std::string& label,double rate) {
    if(std::abs(rate)>std::numeric_limits<double>::max()/100)
        return signedMetric(label+"(fraction): ",rate);
    return signedMetric(label,rate*100,"%");
}
}
ftxui::Element DashboardScreen::render(int width, bool byClass) const {
    using namespace ftxui;
    const auto& state=app_.state();
    Elements content{text("Dashboard")|bold|color(Color::RGB(42,76,105)),
        paragraph(state.exampleData ? "SYNTHETIC EXAMPLE DATA - not real market prices" : "User CSV data - supplied offline")};
    if(!state.currentValuation || !state.historical || state.valueCurve.empty()) {
        content.push_back(paragraph("No holdings / no analysis available. Use Portfolio (2), e to add holdings or load CSV."));
        return vbox(std::move(content));
    }
    const auto& valuation=*state.currentValuation;const auto& history=*state.historical;
    Elements summary{
        paragraph("As of "+history.endDate+" (latest common date)"),
        paragraph("Total value: "+number(valuation.totalValue)),
        paragraph("Total cost: "+number(valuation.totalCost)),
        signedMetric("Total P/L: ",valuation.profitLoss),
        valuation.returnRate ? signedRate("Return(cost): ",*valuation.returnRate) : paragraph("Return(cost): N/A (zero cost)"),
        signedRate("Period return: ",history.returnRate),
        paragraph("Historical MDD: "+number(history.risk.maxDrawdown*100)+"%"),
        paragraph(history.drawdownPeakDate+" -> "+history.drawdownTroughDate)};
    if(width>=74) {
        Elements cards;
        cards.push_back(window(text("Valuation"),vbox({summary[1],summary[2]}))|flex);
        cards.push_back(window(text("Performance"),vbox({summary[3],summary[4]}))|flex);
        cards.push_back(window(text("Risk"),vbox({summary[6],summary[7]}))|flex);
        content.push_back(hbox(std::move(cards)));
        content.push_back(hbox({summary[0],filler(),summary[5]}));
    } else content.push_back(window(text("Portfolio summary"),vbox(std::move(summary))));
    const int columns=std::clamp((width>=74 ? width/2 : width)-4,4,120),pixels=columns*2,rows=20;
    Canvas chart(pixels,rows);
    const double low=history.risk.minPrice,high=history.risk.maxPrice,span=high-low;
    int previousX=0,previousY=0;
    for(std::size_t i=0;i<state.valueCurve.size();++i) {
        const int x=state.valueCurve.size()==1 ? (pixels-1)/2 : static_cast<int>(std::lround(
            static_cast<double>(i)/static_cast<double>(state.valueCurve.size()-1)*(pixels-1)));
        const double relative=span>0 ? (state.valueCurve[i].close-low)/span : 0.5;
        const int y=static_cast<int>(std::lround((1-std::clamp(relative,0.0,1.0))*(rows-1)));
        if(i) chart.DrawPointLine(previousX,previousY,x,y,Color::RGB(42,76,105));
        chart.DrawPoint(x,y,true,Color::RGB(42,76,105));previousX=x;previousY=y;
    }
    auto historyPanel=window(text("Historical value"),vbox({canvas(chart),
        paragraph(history.startDate+" -> "+history.endDate),
        paragraph("Scale: "+number(low)+" .. "+number(high)),
        paragraph("Fixed holdings; x = observation order, y = portfolio value")}));
    struct Slice {std::string label; double value;};
    std::vector<Slice> slices;
    for(const auto& item:valuation.positions) {
        const auto label=byClass ? (item.position.assetClass.empty() ? "Unclassified" : item.position.assetClass) : item.position.ticker;
        auto it=std::find_if(slices.begin(),slices.end(),[&](const Slice& slice){return slice.label==label;});
        if(it==slices.end()) slices.push_back({label,item.marketValue});
        else it->value+=item.marketValue;
    }
    const Color palette[]={Color::RGB(32,66,97),Color::RGB(68,112,136),Color::RGB(137,66,51),Color::RGB(94,109,67),Color::RGB(129,91,128)};
    Canvas ring(54,48);
    std::vector<double> boundaries;
    Elements legend;
    double cumulative=0;
    for(std::size_t i=0;i<slices.size();++i) {
        const double weight=slices[i].value/valuation.totalValue;
        cumulative+=weight;
        boundaries.push_back(cumulative);
        legend.push_back(paragraph(slices[i].label+"  "+number(weight*100)+"%  "+number(slices[i].value))|color(palette[i%5]));
    }
    for(int y=0;y<48;++y) for(int x=0;x<54;++x) {
        const double dx=(x-26.5)/26,dy=(y-23.5)/23;
        const double radius=dx*dx+dy*dy;
        if(radius<0.43 || radius>1) continue;
        double turn=std::atan2(dx,-dy)/(2*std::acos(-1.0));
        if(turn<0) turn+=1;
        auto index=std::upper_bound(boundaries.begin(),boundaries.end(),turn)-boundaries.begin();
        ring.DrawPoint(x,y,true,palette[std::min(static_cast<std::size_t>(index),slices.size()-1)%5]);
    }
    auto amount=number(valuation.totalValue);
    ring.DrawText(std::max(0,27-static_cast<int>(amount.size())),24,amount);
    auto allocation=window(text(byClass ? "Allocation by asset class" : "Allocation by holding"),
        vbox({canvas(ring)|hcenter,vbox(std::move(legend))}));
    content.push_back(width>=74 ? hbox({allocation|flex,historyPanel|flex}) : vbox({allocation,historyPanel}));
    Elements holdings;
    for(const auto& position:valuation.positions) {

        holdings.push_back(paragraph(position.position.ticker+"   Value: "+number(position.marketValue)+" | Weight: "+number(position.weight*100)+"%"));

    }
    content.push_back(window(text("Holdings / weights"),vbox(std::move(holdings))));
    content.push_back(paragraph("PgUp/PgDn or Home/End scroll. Fixed quantities; no fees/taxes/dividends."));
    return vbox(std::move(content));
}
} // namespace risktree::ui
