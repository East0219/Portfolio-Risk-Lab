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
namespace {
std::string number(double value) {std::ostringstream s;s.imbue(std::locale::classic());s<<std::fixed<<std::setprecision(2)<<value;return s.str();}
}
struct HistoricalAnalysisScreen::Impl {
    explicit Impl(const AppController& app):app(app) {}
    const AppController& app;
    std::optional<RiskAnalyzer> analyzer;
    std::optional<HistoricalAnalysis> result;
    std::string first,last,feedback;
    bool example=true;
    std::vector<std::weak_ptr<ftxui::ComponentBase>> controls,inputs;
};
HistoricalAnalysisScreen::HistoricalAnalysisScreen(const AppController& app):impl_(std::make_shared<Impl>(app)) {refresh();}
void HistoricalAnalysisScreen::refresh() {
    auto& s=*impl_;s.result.reset();s.analyzer.reset();s.first.clear();s.last.clear();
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
    LineChart chart(columns,rows);
    for(std::size_t i=0;i<projected.size();++i) {
        const auto& p=projected[i];
        if(projected.size()==1) chart.mark(p.x,p.y,"─",theme::history);
        if(i) {
            const auto& previous=projected[i-1];
            chart.line(previous.x,previous.y,p.x,p.y,
                p.drawdown && previous.drawdown ? theme::loss : theme::history);
        }
    }
    std::string markers(static_cast<std::size_t>(columns),' ');
    for(const auto& p:projected) if(p.peak || p.trough) {
        chart.mark(p.x,p.y,p.peak ? "P" : "T",theme::loss);
        auto& mark=markers[static_cast<std::size_t>(p.x)];
        mark=mark!=' ' ? '*' : p.peak ? 'P' : 'T';
    }
    return vbox({
        text(tr("Actual: ")+r.startDate+" -> "+r.endDate),
        text(tr("Value ")+number(r.startValue)+" -> "+number(r.endValue)+tr(" | Return ")+number(r.returnRate*100)+"%")|
            color(r.returnRate<0 ? theme::loss : theme::gain),
        text(tr("Max ")+number(r.risk.maxPrice)+" @ "+r.maxDate+tr(" | Min ")+number(r.risk.minPrice)+" @ "+r.minDate),
        text(tr("MDD ")+number(r.risk.maxDrawdown*100)+"% | "+r.drawdownPeakDate+" -> "+r.drawdownTroughDate),
        text(tr("Chart scale: ")+number(r.risk.minPrice)+" .. "+number(r.risk.maxPrice)),
        chart.render(),text(markers),
        text(r.risk.maxDrawdown>0 ? tr("Red: MDD path | P peak, T trough (* same column)") : tr("No drawdown; no peak/trough markers"))});
}
ftxui::Component HistoricalAnalysisScreen::component(std::function<void()> back,
    std::function<ftxui::Dimensions()> dimensions) {
    using namespace ftxui;auto s=impl_;auto self=*this;
    InputOption inputOption;
    inputOption.multiline=false;
    inputOption.on_change=[self]() mutable{self.apply();};
    inputOption.on_enter=[self]() mutable{self.apply();};
    auto first=Input(&s->first,"YYYY-MM-DD",inputOption),last=Input(&s->last,"YYYY-MM-DD",inputOption);
    auto applyButton=Button(&tr("Apply"),[self]() mutable{self.apply();});
    auto full=Button(&tr("Full period"),[self]() mutable{self.refresh();});
    auto leave=Button(&tr("Back"),std::move(back));
    s->inputs={first,last};s->controls={first,last,applyButton,full,leave};
    auto buttons=Container::Horizontal({applyButton,full,leave});
    auto layout=Container::Vertical({first,last,buttons});
    auto renderer=Renderer(layout,[s,self,first,last,buttons,dimensions] {
        const auto size=dimensions();
        return vbox({text(s->example ? tr("Historical Analysis | SYNTHETIC EXAMPLE") : tr("Historical Analysis | user CSV"))|bold,
            hbox({text(tr("Start ")),first->Render(),text(tr(" End ")),last->Render()}),buttons->Render(),
            self.render(size.dimx,size.dimy),paragraph(localizedStatus(s->feedback))|color(theme::warning),
            text(tr("Dates update on edit | Tab focus | Enter Apply | Esc/Back return"))})|border;
    });
    return CatchEvent(renderer,[s](Event event) {
        if(event!=Event::Tab && event!=Event::TabReverse) return false;
        std::size_t current=0;
        for(std::size_t i=0;i<s->controls.size();++i)
            if(const auto c=s->controls[i].lock();c && c->Focused()) {current=i;break;}
        const auto next=event==Event::Tab ? (current+1)%s->controls.size() : (current+s->controls.size()-1)%s->controls.size();
        if(const auto c=s->controls[next].lock()) c->TakeFocus();return true;
    });
}
} // namespace risktree::ui
