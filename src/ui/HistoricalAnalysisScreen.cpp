#include "Language.hpp"
#include "ui/Charts.hpp"
#include "ui/HistoricalAnalysisScreen.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>
namespace risktree::ui {
struct HistoricalAnalysisScreen::Impl {
    explicit Impl(const AppController& app):app(app) {}
    const AppController& app;
    std::optional<RiskAnalyzer> analyzer;
    std::optional<HistoricalAnalysis> result;
    std::string first,last,feedback;
    bool example=true;
    bool showContributions=false;
    int contributionRow=0;
    std::vector<std::weak_ptr<ftxui::ComponentBase>> controls,inputs;
};
HistoricalAnalysisScreen::HistoricalAnalysisScreen(const AppController& app):impl_(std::make_shared<Impl>(app)) {refresh();}
void HistoricalAnalysisScreen::refresh() {
    auto& s=*impl_;s.result.reset();s.analyzer.reset();s.first.clear();s.last.clear();
    s.showContributions=false;s.contributionRow=0;
    s.example=s.app.state().exampleData;
    try {
        s.analyzer.emplace(s.app.state().portfolio,s.app.state().history);
        if(s.analyzer->empty()) {s.feedback="No common historical observations / no holdings";return;}
        s.first=s.analyzer->values().at(0).date;s.last=s.analyzer->values().at(s.analyzer->size()-1).date;
        (void)apply();
    } catch(const std::exception& e) {s.feedback="Error: "+std::string(e.what());}
}
bool HistoricalAnalysisScreen::setDates(std::string first,std::string last) {
    impl_->first=std::move(first);impl_->last=std::move(last);return apply();
}
bool HistoricalAnalysisScreen::apply() {
    auto& s=*impl_;s.result.reset();
    s.contributionRow=0;
    try {
        if(!s.analyzer || s.analyzer->empty()) {s.feedback="No common historical observations / no holdings";return false;}
        s.result=s.analyzer->analyzeDates(s.first,s.last);
        if(!s.result) {s.feedback="No observations in requested date range";return false;}
        s.feedback=s.result->end-s.result->begin==1 ? "Single observation: return and MDD are zero" :
            "Available common dates only; requested bounds are inclusive";
        return true;
    } catch(const std::exception& e) {s.feedback="Error: "+std::string(e.what());return false;}
}
const std::optional<HistoricalAnalysis>& HistoricalAnalysisScreen::analysis() const {return impl_->result;}
const std::string& HistoricalAnalysisScreen::feedback() const {return impl_->feedback;}
bool HistoricalAnalysisScreen::typing() const {
    for(const auto& weak:impl_->inputs) if(const auto input=weak.lock();input && input->Focused()) return true;
    return false;
}
std::vector<HistoricalPlotPoint> HistoricalAnalysisScreen::plot(int width,int height) const {
    if(width<1 || height<1) throw std::invalid_argument("Plot dimensions must be positive");
    std::vector<HistoricalPlotPoint> points;
    const auto& s=*impl_;if(!s.result) return points;
    const auto& r=*s.result;const auto count=r.end-r.begin;
    points.reserve(count);
    const double span=r.risk.maxPrice-r.risk.minPrice;
    for(std::size_t i=r.begin;i<r.end;++i) {
        const double ratio=span>0 ? (s.analyzer->values().at(i).close-r.risk.minPrice)/span : 0.5;
        const int x=count==1 ? (width-1)/2 : static_cast<int>(std::lround(
            static_cast<double>(i-r.begin)/static_cast<double>(count-1)*(width-1)));
        const int y=static_cast<int>(std::lround((1-std::clamp(ratio,0.0,1.0))*(height-1)));
        const bool hasDrop=r.risk.maxDrawdown>0;
        points.push_back({i,x,y,hasDrop && i>=r.risk.drawdownPeakIndex && i<=r.risk.drawdownTroughIndex,
            hasDrop && i==r.risk.drawdownPeakIndex,hasDrop && i==r.risk.drawdownTroughIndex});
    }
    return points;
}
ftxui::Element HistoricalAnalysisScreen::render(int width,int height) const {
    using namespace ftxui;
    if(!analysis()) return paragraph(localizedStatus(feedback()))|color(theme::warning);
    const auto& r=*analysis();
    const int columns=std::clamp(width-4,4,240),rows=std::clamp(height-16,3,10);
    const auto projected=plot(columns,rows);
    LineChart chart(columns,rows+2);
    std::vector<LineChart::Sample> samples;
    const auto span=r.risk.maxPrice-r.risk.minPrice;
    for(const auto& p:projected) {
        const auto value=impl_->analyzer->values().at(p.index).close;
        samples.push_back({1-(1+(1-(span>0 ? (value-r.risk.minPrice)/span : 0.5))*(rows-1))/(rows+1),
            p.drawdown && !p.peak ? theme::loss : theme::history});
    }
    chart.curve(samples);
    for(const auto& point:projected) {
        if(point.index==r.risk.maxIndex)chart.label(point.x,point.y,"P");
        if(point.index==r.risk.minIndex)chart.label(point.x,point.y+2,"T");
    }
    return vbox({
        text(tr("Actual: ")+r.startDate+" -> "+r.endDate),
        text(tr("Value ")+displayNumber(r.startValue)+" -> "+displayNumber(r.endValue)+tr(" | Return ")+displayNumber(r.returnRate*100)+"%")|
            color(r.returnRate<0 ? theme::loss : theme::gain),
        text(tr("Max ")+displayNumber(r.risk.maxPrice)+" @ "+r.maxDate+tr(" | Min ")+displayNumber(r.risk.minPrice)+" @ "+r.minDate),
        text(tr("MDD ")+displayNumber(r.risk.maxDrawdown*100)+"% | "+r.drawdownPeakDate+" -> "+r.drawdownTroughDate),
        text(tr("Chart scale: ")+displayNumber(r.risk.minPrice)+" .. "+displayNumber(r.risk.maxPrice)),
        chart.render(),
        text(tr("Red: MDD path | P maximum, T minimum)"))});
}
ftxui::Component HistoricalAnalysisScreen::component(std::function<void()> back,
    std::function<ftxui::Dimensions()> dimensions) {
    using namespace ftxui;auto s=impl_;auto self=*this;
    InputOption inputOption;
    inputOption.multiline=false;
    inputOption.on_change=[self]() mutable{self.apply();};
    inputOption.on_enter=[self]() mutable{self.apply();};
    auto first=Input(&s->first,"YYYY-MM-DD",inputOption),last=Input(&s->last,"YYYY-MM-DD",inputOption);
    auto applyButton=Button(&tr("Apply"),[self]() mutable{self.apply();},actionStyle(true));
    auto full=Button(&tr("Full period"),[self]() mutable{self.refresh();},actionStyle());
    auto leave=Button(&tr("Back"),std::move(back),actionStyle());
    auto contributions=Button(&tr("Contributions"),[s]{s->showContributions=!s->showContributions;},actionStyle());
    s->inputs={first,last};s->controls={first,last,applyButton,full,contributions,leave};
    auto buttons=Container::Horizontal({applyButton,full,contributions,leave});
    auto layout=Container::Vertical({first,last,buttons});
    auto renderer=Renderer(layout,[s,self,first,last,buttons,dimensions] {
        const auto size=dimensions();
        Element body;
        if(s->showContributions && s->result) {
            const auto& period=*s->result;
            const auto& state=s->app.state();
            Elements rows;
            for(const auto& item:RiskAnalyzer::contributions(state.portfolio,state.history,period)) {
                auto row=paragraph(item.ticker+"   "+displayNumber(item.profitLoss))|
                    color(item.profitLoss<0 ? theme::loss : theme::gain);
                if(static_cast<int>(rows.size())==s->contributionRow) row=row|focus;
                rows.push_back(std::move(row));
            }
            body=vbox({text(period.startDate+" -> "+period.endDate),
                text(tr("   P/L change ")+displayNumber(period.profitLoss)),
                vbox(std::move(rows))|vscroll_indicator|yframe|flex,
                text("PgUp / PgDn")})|flex;
        } else body=self.render(size.dimx,size.dimy);
        return vbox({text(s->example ? tr("Historical Analysis | SYNTHETIC EXAMPLE") : tr("Historical Analysis | imported data"))|bold,
            hbox({text(tr("Start ")),first->Render(),text(tr(" End ")),last->Render()}),buttons->Render(),
            body,paragraph(localizedStatus(s->feedback))|color(theme::warning),
            text(tr("Dates update on edit | Tab focus | Enter Apply | Esc/Back return"))})|border|bgcolor(theme::card);
    });
    return CatchEvent(renderer,[s,self](Event event) {
        if(s->showContributions && s->result && !self.typing() &&
            (event==Event::PageUp || event==Event::PageDown)) {
            const int lastRow=static_cast<int>(s->app.state().portfolio.size())-1;
            s->contributionRow=std::clamp(s->contributionRow+(event==Event::PageUp ? -3 : 3),0,lastRow);
            return true;
        }
        if(event!=Event::Tab && event!=Event::TabReverse) return false;
        std::size_t current=0;
        for(std::size_t i=0;i<s->controls.size();++i)
            if(const auto c=s->controls[i].lock();c && c->Focused()) {current=i;break;}
        const auto next=event==Event::Tab ? (current+1)%s->controls.size() : (current+s->controls.size()-1)%s->controls.size();
        if(const auto c=s->controls[next].lock()) c->TakeFocus();return true;
    });
}
} // namespace risktree::ui
