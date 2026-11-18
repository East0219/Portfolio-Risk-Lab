#include "ui/WhatIfScreen.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <locale>
#include <limits>
#include <sstream>
#include <stdexcept>
namespace risktree::ui {
namespace {
std::string number(double value) {
    std::ostringstream out;out.imbue(std::locale::classic());
    if(std::abs(value)>=1e9) out<<std::scientific;else out<<std::fixed;
    out<<std::setprecision(2)<<value;return out.str();
}
double percent(const std::string& text) {
    double value=0;const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value);
    if(parsed.ec!=std::errc{} || parsed.ptr!=text.data()+text.size() || !std::isfinite(value))
        throw std::invalid_argument("Enter a finite percentage without spaces");
    return value/100;
}
std::string rateLabel(double rate) {
    if(std::abs(rate)>std::numeric_limits<double>::max()/100) return number(rate)+" (fraction)";
    const double value=rate*100;
    std::ostringstream out;out.imbue(std::locale::classic());out<<std::setprecision(4)<<value<<'%';return out.str();
}
}
struct WhatIfScreen::Impl {
    explicit Impl(const AppController& app):app(app) {}
    const AppController& app;
    int preset=1,pattern=0,ticker=0,detail=0,scroll=0;
    std::vector<std::string> tickers,rates;
    std::string rateText,feedback;
    std::optional<ScenarioEngine> engine;
    std::optional<ScenarioResult> result;
    std::optional<ScenarioSummary> summary;
    std::vector<PricePoint> past;
    std::vector<WhatIfCurvePoint> curve;
    std::vector<std::weak_ptr<ftxui::ComponentBase>> controls;
    std::weak_ptr<ftxui::ComponentBase> input;
    bool example=true;
};
WhatIfScreen::WhatIfScreen(const AppController& app):impl_(std::make_shared<Impl>(app)) {refresh();}
void WhatIfScreen::refresh() {
    auto& s=*impl_;s.engine.reset();s.result.reset();s.summary.reset();s.curve.clear();s.tickers.clear();s.rates.clear();s.past.clear();
    s.preset=1;s.pattern=0;s.ticker=0;s.detail=0;s.scroll=0;s.rateText="0";s.example=s.app.state().exampleData;
    try {
        if(!s.app.state().historical) {s.feedback="No holdings/common history; load portfolio first";return;}
        s.engine.emplace(s.app.state().portfolio,s.app.state().history);
        for(const auto& holding:s.app.state().portfolio.positions()) {s.tickers.push_back(holding.ticker);s.rates.push_back("0");}
        const auto& values=s.app.state().valueCurve;
        const auto begin=values.size()>20 ? values.size()-20 : 0;
        s.past.assign(values.begin()+static_cast<std::ptrdiff_t>(begin),values.end());
        (void)apply();
    } catch(const std::exception& e) {s.feedback="Error: "+std::string(e.what());}
}
bool WhatIfScreen::setPreset(ScenarioPreset preset) {
    auto& s=*impl_;s.preset=static_cast<int>(preset);
    if(s.preset>=0 && s.preset<3) {
        const std::string value=s.preset==0 ? "10" : s.preset==1 ? "0" : "-20";
        for(auto& rate:s.rates) rate=value;s.rateText=value;
    }
    return apply();
}
bool WhatIfScreen::setPattern(ScenarioPattern pattern) {impl_->pattern=static_cast<int>(pattern);return apply();}
void WhatIfScreen::selectTicker(std::size_t index) {
    auto& s=*impl_;if(index>=s.tickers.size()) throw std::out_of_range("Unknown ticker selection");
    s.ticker=static_cast<int>(index);s.rateText=s.rates[index];s.scroll=0;
}
bool WhatIfScreen::setChange(std::string_view ticker,std::string value) {
    auto& s=*impl_;
    for(std::size_t i=0;i<s.tickers.size();++i) if(s.tickers[i]==ticker) {
        s.rates[i]=std::move(value);s.preset=3;if(i==static_cast<std::size_t>(s.ticker)) s.rateText=s.rates[i];return apply();
    }
    s.result.reset();s.summary.reset();s.curve.clear();s.feedback="Error: Unknown change ticker";return false;
}
bool WhatIfScreen::apply() {
    auto& s=*impl_;s.result.reset();s.summary.reset();s.curve.clear();s.scroll=0;
    try {
        if(!s.engine) {s.feedback="No holdings/common history; load portfolio first";return false;}
        if(s.preset<0 || s.preset>3 || s.pattern<0 || s.pattern>2) throw std::invalid_argument("Invalid scenario selection");
        std::vector<ScenarioChange> changes;
        if(s.preset==3) for(std::size_t i=0;i<s.tickers.size();++i) changes.push_back({s.tickers[i],percent(s.rates[i])});
        auto generated=s.engine->generate(static_cast<ScenarioPreset>(s.preset),static_cast<ScenarioPattern>(s.pattern),changes);
        auto summary=generated.summary();
        for(const auto& point:s.past) s.curve.push_back({point.date,point.close,false});
        for(std::size_t day=1;day<generated.values().size();++day) {
            const auto& point=generated.values().at(day);s.curve.push_back({point.date,point.close,true});
        }
        s.result=std::move(generated);s.summary=std::move(summary);
        s.feedback="Assumptions only. Fixed holdings; no fees/taxes/dividends.";return true;
    } catch(const std::exception& e) {s.feedback="Error: "+std::string(e.what());return false;}
}
bool WhatIfScreen::typing() const {const auto input=impl_->input.lock();return input && input->Focused();}
const std::string& WhatIfScreen::feedback() const {return impl_->feedback;}
const std::optional<ScenarioResult>& WhatIfScreen::result() const {return impl_->result;}
const std::optional<ScenarioSummary>& WhatIfScreen::summary() const {return impl_->summary;}
const std::vector<WhatIfCurvePoint>& WhatIfScreen::curve() const {return impl_->curve;}
ftxui::Element WhatIfScreen::renderOverview(int width) const {
    using namespace ftxui;const auto& s=*impl_;
    if(!s.summary) return paragraph("No valid scenario. "+s.feedback)|color(Color::Yellow);
    const auto& r=*s.summary;
    const int columns=std::clamp(width-4,4,200),height=8;
    Canvas chart(columns*2,height);
    double low=s.curve.front().value,high=low;
    for(const auto& p:s.curve) {low=std::min(low,p.value);high=std::max(high,p.value);}
    int previousX=0,previousY=0,boundary=0;
    for(std::size_t i=0;i<s.curve.size();++i) {
        const int x=static_cast<int>(std::lround(static_cast<double>(i)/static_cast<double>(s.curve.size()-1)*(columns*2-1)));
        const double relative=high>low ? (s.curve[i].value-low)/(high-low) : 0.5;
        const int y=static_cast<int>(std::lround((1-relative)*(height-1)));
        const auto color=s.curve[i].future ? Color::Yellow : Color::Cyan;
        if(i) chart.DrawPointLine(previousX,previousY,x,y,color);chart.DrawPoint(x,y,true,color);
        if(!s.curve[i].future) boundary=x/2;previousX=x;previousY=y;
    }
    std::string marks(static_cast<std::size_t>(columns),' ');marks[static_cast<std::size_t>(boundary)]='|';
    const auto& risk=r.risk;
    return vbox({text("Before "+number(r.before.totalValue)+" -> After "+number(r.after.totalValue)),
        text("Change "+number(r.valueChange)+" | Return "+rateLabel(r.returnRate))|color(r.valueChange<0 ? Color::Red : Color::Green),
        text("P/L(cost) "+number(r.before.profitLoss)+" -> "+number(r.after.profitLoss)+" | Future MDD "+rateLabel(risk.maxDrawdown)),
        text(s.result->values().at(risk.drawdownPeakIndex).date+" -> "+s.result->values().at(risk.drawdownTroughIndex).date),
        canvas(chart),text(marks),text("H cyan history | F yellow what-if | "+number(low)+".."+number(high)),
        text("Boundary "+s.result->values().at(0).date+" | End "+s.result->values().at(30).date)});
}
ftxui::Component WhatIfScreen::component(std::function<void()> back,std::function<ftxui::Dimensions()> dimensions) {
    using namespace ftxui;auto self=*this;auto s=impl_;
    MenuOption presetOption=MenuOption::Horizontal();presetOption.on_change=[self,s]() mutable{self.setPreset(static_cast<ScenarioPreset>(s->preset));};
    auto presets=Menu(std::vector<std::string>{"Optimistic","Neutral","Pessimistic","Custom"},&s->preset,presetOption);
    MenuOption pathOption=MenuOption::Horizontal();pathOption.on_change=[self,s]() mutable{self.setPattern(static_cast<ScenarioPattern>(s->pattern));};
    auto patterns=Menu(std::vector<std::string>{"Trend","Crash/recovery","Oscillating"},&s->pattern,pathOption);
    MenuOption tickerOption=MenuOption::Horizontal();tickerOption.on_change=[self,s]() mutable{if(!s->tickers.empty()) self.selectTicker(static_cast<std::size_t>(s->ticker));};
    auto tickers=Menu(&s->tickers,&s->ticker,tickerOption);
    InputOption input;input.multiline=false;
    input.on_change=[self,s]() mutable {if(!s->tickers.empty()) self.setChange(s->tickers[static_cast<std::size_t>(s->ticker)],s->rateText);};
    input.on_enter=[self]() mutable{self.apply();};
    auto rate=Input(&s->rateText,"percent",input);s->input=rate;
    MenuOption detailOption=MenuOption::Horizontal();detailOption.on_change=[s]{s->scroll=0;};
    auto details=Menu(std::vector<std::string>{"Overview","Contributions","Future prices"},&s->detail,detailOption);
    ButtonOption backOption;backOption.transform=[](const EntryState& state) {
        auto label=text(state.label);return state.focused ? label|inverted : label;
    };
    auto leave=Button("Back",std::move(back),backOption);
    s->controls={presets,patterns,tickers,rate,details,leave};
    auto layout=Container::Vertical({presets,patterns,tickers,rate,details,leave});
    auto renderer=Renderer(layout,[self,s,presets,patterns,tickers,rate,details,leave,dimensions] {
        const auto terminalSize=dimensions();Element body;
        if(s->detail==0 || !s->summary) body=self.renderOverview(terminalSize.dimx);
        else {
            Elements lines;
            if(s->detail==1) for(std::size_t i=0;i<s->summary->contributions.size();++i) {
                const auto& c=s->summary->contributions[i];
                auto line=paragraph(c.ticker+" | change "+number(c.valueChange)+" | contribution "+rateLabel(c.returnContribution));
                if(i==static_cast<std::size_t>(s->scroll)) line=line|focus;lines.push_back(line);
            } else for(std::size_t day=0;day<=30;++day) {
                auto line=paragraph(s->result->values().at(day).date+" | price "+number(s->result->prices()[static_cast<std::size_t>(s->ticker)].at(day).close)+
                    " | value "+number(s->result->values().at(day).close));
                if(day==static_cast<std::size_t>(s->scroll)) line=line|focus;lines.push_back(line);
            }
            body=vbox(std::move(lines))|vscroll_indicator|frame|flex;
        }
        return vbox({text("What-if Simulator | "+std::string(s->example ? "SYNTHETIC EXAMPLE" : "user CSV"))|bold,
            text("WHAT-IF ASSUMPTIONS ONLY - NOT A FORECAST")|color(Color::Yellow),presets->Render()|xframe,
            patterns->Render()|xframe,hbox({tickers->Render()|xframe|flex,text(" Change %: "),rate->Render()|size(WIDTH,EQUAL,12)}),
            details->Render(),body|flex,paragraph(s->feedback)|color(Color::Yellow),leave->Render(),
            text("Tab focus | arrows select | PgUp/PgDn Home/End details | Esc back")})|border;
    });
    return CatchEvent(renderer,[s,self](Event event) mutable {
        if(event==Event::Tab || event==Event::TabReverse) {
            std::size_t current=0;
            for(std::size_t i=0;i<s->controls.size();++i) if(const auto c=s->controls[i].lock();c && c->Focused()) {current=i;break;}
            const auto next=event==Event::Tab ? (current+1)%s->controls.size() : (current+s->controls.size()-1)%s->controls.size();
            if(const auto c=s->controls[next].lock()) c->TakeFocus();return true;
        }
        if(self.typing() || s->detail==0 || !s->summary) return false;
        const int last=s->detail==1 ? static_cast<int>(s->summary->contributions.size())-1 : 30;
        if(event==Event::Home) s->scroll=0;
        else if(event==Event::End) s->scroll=last;
        else if(event==Event::PageDown) s->scroll=std::min(last,s->scroll+3);
        else if(event==Event::PageUp) s->scroll=std::max(0,s->scroll-3);
        else return false;return true;
    });
}
} // namespace risktree::ui
