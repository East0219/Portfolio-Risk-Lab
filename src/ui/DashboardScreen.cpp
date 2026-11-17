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
    return paragraph(label+tag+number(value)+suffix)|color(value<0 ? Color::Red : value>0 ? Color::Green : Color::White);
}
ftxui::Element signedRate(const std::string& label,double rate) {
    if(std::abs(rate)>std::numeric_limits<double>::max()/100)
        return signedMetric(label+"(fraction): ",rate);
    return signedMetric(label,rate*100,"%");
}
}
ftxui::Element DashboardScreen::render(int width) const {
    using namespace ftxui;
    const auto& state=app_.state();
    Elements content{text("Dashboard")|bold|color(Color::Cyan),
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
    content.push_back(window(text("Portfolio summary"),vbox(std::move(summary))));
    const int columns=std::clamp(width-4,4,120),pixels=columns*2,rows=20;
    Canvas chart(pixels,rows);
    const double low=history.risk.minPrice,high=history.risk.maxPrice,span=high-low;
    int previousX=0,previousY=0;
    for(std::size_t i=0;i<state.valueCurve.size();++i) {
        const int x=state.valueCurve.size()==1 ? (pixels-1)/2 : static_cast<int>(std::lround(
            static_cast<double>(i)/static_cast<double>(state.valueCurve.size()-1)*(pixels-1)));
        const double relative=span>0 ? (state.valueCurve[i].close-low)/span : 0.5;
        const int y=static_cast<int>(std::lround((1-std::clamp(relative,0.0,1.0))*(rows-1)));
        if(i) chart.DrawPointLine(previousX,previousY,x,y,Color::Cyan);
        chart.DrawPoint(x,y,true,Color::Cyan);previousX=x;previousY=y;
    }
    content.push_back(window(text("Historical value"),vbox({canvas(chart),
        paragraph(history.startDate+" -> "+history.endDate),
        paragraph("Scale: "+number(low)+" .. "+number(high)),
        paragraph("Fixed holdings; x = observation order, y = portfolio value")})));
    Elements holdings;
    for(const auto& position:valuation.positions) {
        holdings.push_back(paragraph(position.position.ticker)|bold);
        holdings.push_back(paragraph("Value: "+number(position.marketValue)+" | Weight: "+number(position.weight*100)+"%"));
        holdings.push_back(gauge(static_cast<float>(position.weight))|color(Color::Cyan));
    }
    content.push_back(window(text("Holdings / weights"),vbox(std::move(holdings))));
    content.push_back(paragraph("PgUp/PgDn or Home/End scroll. Fixed quantities; no fees/taxes/dividends."));
    return vbox(std::move(content));
}
} // namespace risktree::ui
