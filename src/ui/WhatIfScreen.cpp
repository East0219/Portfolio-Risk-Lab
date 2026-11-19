#include "ui/TranslatedMenu.hpp"
#include "ui/Charts.hpp"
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
    if(std::abs(rate)>std::numeric_limits<double>::max()/100) return number(rate)+tr(" (fraction)");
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
    std::vector<PriceTargets> targets;
    std::vector<bool> drawn;
    std::vector<PriceSeries> history;
    ftxui::Box priceBox,valueBox,homeBox,deleteBox,resetBox;
    int day=1, start=0, end=0, hover=0;
    bool dragging=false,example=true,zoom=false;
    ftxui::Box zoomBox;
    ftxui::CapturedMouse capture;
    double low=0,high=1;
    std::string exact;
    std::weak_ptr<ftxui::ComponentBase> targetInput;
};
WhatIfScreen::WhatIfScreen(const AppController& app):impl_(std::make_shared<Impl>(app)) {refresh();}
void WhatIfScreen::refresh() {
    auto& s=*impl_;s.engine.reset();s.result.reset();s.summary.reset();s.curve.clear();s.tickers.clear();s.rates.clear();s.past.clear();
    endDrag();s.zoom=false;
    s.preset=1;s.pattern=0;s.ticker=0;s.detail=0;s.scroll=0;s.rateText="0";s.example=s.app.state().exampleData;
    try {
        if(!s.app.state().historical) {s.feedback="No holdings/common history; load portfolio first";return;}
        s.targets.assign(s.app.state().portfolio.size(),{});
        s.drawn.assign(s.targets.size(),false); s.history=s.app.state().history;
        s.day=1; s.dragging=false; s.exact.clear();
        s.engine.emplace(s.app.state().portfolio,s.app.state().history);
        for(const auto& holding:s.app.state().portfolio.positions()) {s.tickers.push_back(holding.ticker);s.rates.push_back("0");}
        const auto& values=s.app.state().valueCurve;

        s.start=std::max(0,static_cast<int>(values.size())-11);
        s.hover=static_cast<int>(values.size())-1;
        s.past=values;
        (void)apply();
    } catch(const std::exception& e) {s.feedback="Error: "+std::string(e.what());}
}
bool WhatIfScreen::setPreset(ScenarioPreset preset) {
    auto& s=*impl_;s.preset=static_cast<int>(preset);
    s.targets.assign(s.tickers.size(),{});s.drawn.assign(s.tickers.size(),false);
    if(s.preset>=0 && s.preset<3) {
        const std::string value=s.preset==0 ? "10" : s.preset==1 ? "0" : "-20";
        for(auto& rate:s.rates) rate=value;
        s.rateText=value;
    }
    return apply();
}
bool WhatIfScreen::setPattern(ScenarioPattern pattern) {impl_->targets.assign(impl_->tickers.size(),{});impl_->drawn.assign(impl_->tickers.size(),false);impl_->pattern=static_cast<int>(pattern);return apply();}
void WhatIfScreen::selectTicker(std::size_t index) {
    auto& s=*impl_;if(index>=s.tickers.size()) throw std::out_of_range("Unknown ticker selection");
    s.ticker=static_cast<int>(index);s.rateText=s.rates[index];s.scroll=0;
}
bool WhatIfScreen::setChange(std::string_view ticker,std::string value) {
    auto& s=*impl_;
    for(std::size_t i=0;i<s.tickers.size();++i) if(s.tickers[i]==ticker) {
        s.drawn[i]=false;s.targets[i]={};s.rates[i]=std::move(value);s.preset=3;if(i==static_cast<std::size_t>(s.ticker)) s.rateText=s.rates[i];return apply();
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
        for(std::size_t i=0;i<s.targets.size();++i) {
            const auto& targets=s.targets[i];
            if(s.drawn[i])
                generated.replacePath(s.tickers[i],targets);
        }
        auto summary=generated.summary();
        for(const auto& point:s.past) s.curve.push_back({point.date,point.close,false});
        for(std::size_t day=1;day<generated.values().size();++day) {
            const auto& point=generated.values().at(day);s.curve.push_back({point.date,point.close,true});
        }
        s.result=std::move(generated);s.summary=std::move(summary);
        s.feedback="Assumptions only. Fixed holdings; no fees/taxes/dividends.";return true;
    } catch(const std::exception& e) {s.feedback="Error: "+std::string(e.what());return false;}
}
bool WhatIfScreen::setTarget(int day,std::optional<double> price) {
    auto& s=*impl_;
    if(!s.result || day<1 || day>30) return false;
    try {
        auto targets=s.targets[s.ticker];
        if(!price && !targets[day]) return true;
        targets[day]=price;
        s.result->replacePath(s.tickers[s.ticker],targets);
        s.targets[s.ticker]=targets;
        s.drawn[s.ticker]=true;
        s.summary=s.result->summary();
        s.preset=3;
        for(std::size_t d=1;d<=30;++d)
            s.curve[s.past.size()+d-1].value=s.result->values().at(d).close;
        s.feedback="Target applied";
        return true;
    } catch(const std::exception& error) {
        s.feedback=std::string("Error: ")+error.what();
        return false;
    }
}
bool WhatIfScreen::typing() const {const auto input=impl_->input.lock();const auto exact=impl_->targetInput.lock();return (input && input->Focused()) || (exact && exact->Focused());}
const std::string& WhatIfScreen::feedback() const {return impl_->feedback;}
const std::optional<ScenarioResult>& WhatIfScreen::result() const {return impl_->result;}
const std::optional<ScenarioSummary>& WhatIfScreen::summary() const {return impl_->summary;}
const std::vector<WhatIfCurvePoint>& WhatIfScreen::curve() const {return impl_->curve;}
ftxui::Element WhatIfScreen::renderOverview(int width) const {
    using namespace ftxui;const auto& s=*impl_;
    if(!s.summary) return paragraph(tr("No valid scenario. ")+localizedStatus(s.feedback))|color(theme::warning);
    const auto& r=*s.summary;
    const int columns=std::clamp(width-4,4,200),height=3;
    LineChart chart(columns,height);
    double low=s.curve.front().value,high=low;
    for(const auto& p:s.curve) {low=std::min(low,p.value);high=std::max(high,p.value);}
    int previousX=0,previousY=0,boundary=0;
    for(std::size_t i=0;i<s.curve.size();++i) {
        const int x=static_cast<int>(std::lround(static_cast<double>(i)/static_cast<double>(s.curve.size()-1)*(columns-1)));
        const double relative=high>low ? (s.curve[i].value-low)/(high-low) : 0.5;
        const int y=static_cast<int>(std::lround((1-relative)*(height-1)));
        const auto color=s.curve[i].future ? theme::future : theme::history;
        if(i) chart.line(previousX,previousY,x,y,color);
        if(!s.curve[i].future) boundary=x;
        previousX=x;previousY=y;
    }
    std::string marks(static_cast<std::size_t>(columns),' ');marks[static_cast<std::size_t>(boundary)]='|';
    const auto& risk=r.risk;
    return vbox({text(tr("Before ")+number(r.before.totalValue)+tr(" -> After ")+number(r.after.totalValue)),
        text(tr("Change ")+number(r.valueChange)+tr(" | Return ")+rateLabel(r.returnRate))|color(r.valueChange<0 ? theme::loss : theme::gain),
        text(tr("P/L(cost) ")+number(r.before.profitLoss)+" -> "+number(r.after.profitLoss)+tr(" | Future MDD ")+rateLabel(risk.maxDrawdown)),
        text(s.result->values().at(risk.drawdownPeakIndex).date+" -> "+s.result->values().at(risk.drawdownTroughIndex).date),
        chart.render(),text(marks),text(tr("Blue history | Violet what-if | ")+number(low)+".."+number(high)),
        text(tr("Boundary ")+s.result->values().at(0).date+tr(" | End ")+s.result->values().at(30).date)});
}
void WhatIfScreen::endDrag() {impl_->dragging=false;impl_->capture.reset();}
ftxui::Element WhatIfScreen::timeline(int width,int rows) const {
    using namespace ftxui;
    auto& s=*impl_;
    if(!s.summary) return paragraph(tr("No valid scenario. ")+localizedStatus(s.feedback));
    const auto& series=s.result->prices()[s.ticker];
    const auto& histories=s.history;
    auto history=std::find_if(histories.begin(),histories.end(),[&](const auto& item){return item.ticker()==series.ticker();});
    const int baseline=static_cast<int>(s.past.size())-1;
    s.end=std::min(s.start+40,baseline+30);
    const auto priceAt=[&](int index) {
        if(index>=baseline) return series.at(index-baseline).close;
        return history->at(*history->findDate(s.curve[index].date)).close;
    };
    const int cells=std::clamp(width-2,8,300);
    const auto plot=[&](bool price,int height) {

        auto value=[&](int i){return price ? priceAt(i) : s.curve[i].value;};
        double low=value(s.start),high=low;
        for(int i=s.start;i<=s.end;++i) {low=std::min(low,value(i));high=std::max(high,value(i));}
        if(price) {
            if(!s.dragging) {
                s.low=low*0.75;
                s.high=high<=std::numeric_limits<double>::max()/1.25 ? high*1.25 : high;
            }
            low=s.low;high=s.high;
        }
        // Sample in half-cell coordinates. Coverage blends both halves of each
        // terminal cell, so shallow slopes move continuously across a row.
        std::vector<double> y(cells);
        for(int x=0;x<cells;++x) {
            const double pos=s.start+double(x)*(s.end-s.start)/(cells-1);
            const int left=static_cast<int>(pos);
            const double v=std::lerp(value(left),value(std::min(left+1,s.end)),pos-left);
            y[x]=(high>low ? 1-std::clamp((v-low)/(high-low),0.0,1.0) : 0.5)*(height*2-1);
        }
        auto column=[&](int i){return int(std::lround(double(i-s.start)*(cells-1)/std::max(1,s.end-s.start)));};
        Elements lines;
        for(int row=0;row<height;++row) {
            Elements dots;
            for(int x=0;x<cells;++x) {
                const bool future=x>column(baseline);
                auto shade=[&](int half) {
                    const double mid=(y[std::max(0,x-1)]+y[x])/2;
                    const double next=(y[std::min(cells-1,x+1)]+y[x])/2;
                    const double distance=std::max({0.,std::min({mid,next,y[x]})-half,half-std::max({mid,next,y[x]})});
                    const double coverage=std::clamp(1.15-distance,0.,1.);
                    const int base=x==column(baseline) ? 222 : 255;
                    auto blend=[&](int channel){return int(std::lround(std::lerp(double(base),double(channel),coverage)));};
                    return Color::RGB(blend(future?113:40),blend(future?75:89),blend(future?166:186));
                };
                const int i=s.start+int(std::lround(double(x)*(s.end-s.start)/(cells-1)));
                if(price && i>baseline && column(i)==x && s.targets[s.ticker][i-baseline] && int(y[x]/2)==row)
                    dots.push_back(text("◆")|color(theme::future)|bgcolor(theme::card));
                else dots.push_back(text("▀")|color(shade(2*row))|bgcolor(shade(2*row+1)));
            }
            lines.push_back(hbox(std::move(dots)));
        }
        return vbox(std::move(lines))|size(WIDTH,EQUAL,cells)|size(HEIGHT,EQUAL,height)|reflect(price ? s.priceBox : s.valueBox);

    };
    const auto& m=*s.summary;
    const int i=std::clamp(s.hover,s.start,s.end);
    return vbox({text(series.ticker()+tr("   |   Price   |   history / assumed future"))|bold,
        plot(true,rows),text(s.curve[i].date+tr("   Price ")+number(priceAt(i))+tr("   Portfolio ")+number(s.curve[i].value)),
        plot(false,std::max(1,rows/2)),
        text(tr("Before ")+number(m.before.totalValue)+tr(" -> After ")+number(m.after.totalValue)+tr("   P/L change ")+number(m.valueChange)),
        text(tr("Return ")+rateLabel(m.returnRate)+tr("   Future MDD ")+rateLabel(m.risk.maxDrawdown)+tr("   Boundary ")+series.at(0).date)});
}
ftxui::Component WhatIfScreen::component(std::function<void()> back,std::function<ftxui::Dimensions()> dimensions) {
    using namespace ftxui;auto self=*this;auto s=impl_;
    auto neutralMenu=[] {
        auto opt=MenuOption::Horizontal();
        opt.entries_option.animated_colors={};
        opt.entries_option.transform=[](const EntryState& state) {
            auto label=text(" "+state.label+" ")|color(theme::ink);
            return state.active || state.focused ? label|bold|bgcolor(theme::grid) : label;
        };
        return opt;
    };
    MenuOption presetOption=neutralMenu();presetOption.on_change=[self,s]() mutable{self.setPreset(static_cast<ScenarioPreset>(s->preset));};
    auto presets=Menu(menuLabels({"Optimistic","Neutral","Pessimistic","Custom"}),&s->preset,presetOption);
    MenuOption pathOption=neutralMenu();pathOption.on_change=[self,s]() mutable{self.setPattern(static_cast<ScenarioPattern>(s->pattern));};
    auto patterns=Menu(menuLabels({"Trend","Crash/recovery","Oscillating"}),&s->pattern,pathOption);
    MenuOption tickerOption=neutralMenu();tickerOption.on_change=[self,s]() mutable{if(!s->tickers.empty()) self.selectTicker(static_cast<std::size_t>(s->ticker));};
    auto tickers=Menu(&s->tickers,&s->ticker,tickerOption);
    InputOption input;input.multiline=false;
    input.on_change=[self,s]() mutable {if(!s->tickers.empty()) self.setChange(s->tickers[static_cast<std::size_t>(s->ticker)],s->rateText);};
    input.on_enter=[self]() mutable{self.apply();};
    auto rate=Input(&s->rateText,&tr("percent"),input);s->input=rate;
    MenuOption detailOption=neutralMenu();detailOption.on_change=[s]{s->scroll=0;};
    auto details=Menu(menuLabels({"Overview","Contributions","Future prices","Summary"}),&s->detail,detailOption);
    ButtonOption backOption;backOption.transform=[](const EntryState& state) {
        auto label=text(state.label);return state.focused ? label|inverted : label;
    };
    InputOption targetOptions;targetOptions.multiline=false;
    targetOptions.on_enter=[self,s]() mutable {
        if(!s->result || s->exact.empty()) return;
        try {
            const bool relative=s->exact.back()=='%';
            std::string value=relative ? s->exact.substr(0,s->exact.size()-1) : s->exact;
            if(value.starts_with('+')) value.erase(0,1);
            double price=0;
            auto parsed=std::from_chars(value.data(),value.data()+value.size(),price);
            if(parsed.ec!=std::errc{} || parsed.ptr!=value.data()+value.size())
                throw std::invalid_argument("Enter a price or percentage");
            if(relative) price=s->result->prices()[s->ticker].at(0).close*(1+price/100);
            self.setTarget(s->day,price);
        } catch(const std::exception& error) { s->feedback=error.what(); }
    };
    auto exact=Input(&s->exact,&tr("price / %"),targetOptions);
    s->targetInput=exact;
    auto leave=Button(&tr("Back"),std::move(back),backOption);
    s->controls={presets,patterns,tickers,rate,details,leave,exact};
    auto layout=Container::Vertical({presets,patterns,tickers,rate,details,leave,exact});
    auto renderer=Renderer(layout,[self,s,presets,patterns,tickers,rate,details,leave,exact,dimensions] {
        const auto terminalSize=dimensions();Element body;
        if(s->zoom && s->summary) return vbox({self.timeline(terminalSize.dimx,std::max(3,(terminalSize.dimy-7)*2/3)),
            text(language()==Language::Korean ? "[Z] 축소" : "[Z] Close zoom")|reflect(s->zoomBox)})|border|bgcolor(theme::card)|color(theme::ink);
        if(s->detail==0 || !s->summary) body=self.timeline(terminalSize.dimx,std::clamp((terminalSize.dimy-15)*2/3,2,14));
        else if(s->detail==3) body=self.renderOverview(terminalSize.dimx);
        else {
            Elements lines;
            if(s->detail==1) for(std::size_t i=0;i<s->summary->contributions.size();++i) {
                const auto& c=s->summary->contributions[i];
                auto line=paragraph(c.ticker+tr(" | change ")+number(c.valueChange)+tr(" | contribution ")+rateLabel(c.returnContribution));
                if(i==static_cast<std::size_t>(s->scroll)) line=line|focus;
                lines.push_back(line);
            } else for(std::size_t day=0;day<=30;++day) {
                auto line=paragraph(s->result->values().at(day).date+tr(" | price ")+number(s->result->prices()[static_cast<std::size_t>(s->ticker)].at(day).close)+
                    tr(" | value ")+number(s->result->values().at(day).close));
                if(day==static_cast<std::size_t>(s->scroll)) line=line|focus;
                lines.push_back(line);
            }
            body=vbox(std::move(lines))|vscroll_indicator|frame|flex;
        }
        return vbox({text(tr("What-if Simulator | ")+std::string(s->example ? tr("SYNTHETIC EXAMPLE") : tr("user CSV")))|bold,
            text(tr("WHAT-IF ASSUMPTIONS ONLY - NOT A FORECAST"))|color(Color::RGB(136,66,34)),presets->Render()|xframe,
            patterns->Render()|xframe,hbox({tickers->Render()|xframe|flex,text(tr(" Preset %: ")),rate->Render()|size(WIDTH,EQUAL,12)}),
            details->Render(),body|flex,
            hbox({text(tr("Day ")+std::to_string(s->day)+" [ / ]   "),exact->Render()|size(WIDTH,EQUAL,14),
                s->detail==0 ? text(tr("  [Today]"))|reflect(s->homeBox) : text(""),
                text(tr("  [Delete]"))|reflect(s->deleteBox),text(tr("  [Reset]"))|reflect(s->resetBox)}),
            hbox({leave->Render(),text(language()==Language::Korean ? " [Z] 확대" : " [Z] Zoom")|reflect(s->zoomBox),text("   "+localizedStatus(s->feedback))}),
            text(tr("Drag price | wheel pan | [ ] day | Enter target | Esc back"))})|border|color(theme::ink)|bgcolor(theme::paper)|selectionStyleReset;
    });
    return CatchEvent(renderer,[s,self](Event event) mutable {
        if(s->zoom && (event==Event::Tab || event==Event::TabReverse)) return true;
        if(event==Event::Tab || event==Event::TabReverse) {
            std::size_t current=0;
            for(std::size_t i=0;i<s->controls.size();++i) if(const auto c=s->controls[i].lock();c && c->Focused()) {current=i;break;}
            const auto next=event==Event::Tab ? (current+1)%s->controls.size() : (current+s->controls.size()-1)%s->controls.size();
            if(const auto c=s->controls[next].lock()) c->TakeFocus();
            return true;
        }
        const bool press=event.is_mouse() && event.mouse().motion==Mouse::Pressed && event.mouse().button==Mouse::Left;
        const bool shortcut=!self.typing();
        if(s->detail==0 && ((shortcut && event==Event::Character('z')) || (press && s->zoomBox.Contain(event.mouse().x,event.mouse().y)))) {
            self.endDrag();s->zoom=!s->zoom;return true;
        }
        if(!s->zoom && ((press && s->resetBox.Contain(event.mouse().x,event.mouse().y)) || (shortcut && event==Event::Character('r')))) {
            self.refresh();return true;
        }
        if(s->result) {
            const int baseline=static_cast<int>(s->past.size())-1;
            const int maxStart=std::max(0,baseline+30-40);
            if((!s->zoom && press && s->deleteBox.Contain(event.mouse().x,event.mouse().y)) || (shortcut && event==Event::Delete))
                return self.setTarget(s->day,{});
            if(shortcut && (event==Event::Character('[') || event==Event::Character(']'))) {
                s->day=std::clamp(s->day+(event==Event::Character(']') ? 1 : -1),1,30);
                s->hover=baseline+s->day;s->start=maxStart;return true;
            }
            if(s->detail==0 && event.is_mouse()) {
                const auto m=event.mouse();
                const bool price=s->priceBox.Contain(m.x,m.y);
                const bool over=price || s->valueBox.Contain(m.x,m.y);
                if(over && (m.button==Mouse::WheelUp || m.button==Mouse::WheelDown)) {
                    s->start=std::clamp(s->start+(m.button==Mouse::WheelUp ? -5 : 5),0,maxStart);
                    return true;
                }
                if(!s->zoom && press && s->homeBox.Contain(m.x,m.y)) {s->start=maxStart;return true;}
                if(s->dragging && m.motion==Mouse::Released) {self.endDrag();return true;}
                if(over || s->dragging) {
                    auto& box=price || s->dragging ? s->priceBox : s->valueBox;
                    const double x=double(m.x-box.x_min)/std::max(1,box.x_max-box.x_min);
                    s->hover=s->start+static_cast<int>(std::lround(std::clamp(x,0.0,1.0)*(s->end-s->start)));
                    if(press && price && s->hover>baseline) {
                        s->day=s->hover-baseline;
                        if(auto* app=App::Active()) s->capture=app->CaptureMouse();
                        s->dragging=true;
                    }
                    if(s->dragging) {
                        const double t=double(box.y_max-m.y)/std::max(1,box.y_max-box.y_min);
                        self.setTarget(s->day,std::lerp(s->low,s->high,std::clamp(t,0.0,1.0)));
                        s->hover=baseline+s->day;
                    }
                    return true;
                }
            }
            if(s->detail==0 && shortcut) {
                if(event==Event::Home) {s->start=maxStart;return true;}
                if(event==Event::PageUp || event==Event::PageDown) {
                    s->start=std::clamp(s->start+(event==Event::PageUp ? -5 : 5),0,maxStart);return true;
                }
            }
        }
        if(s->zoom) return true;
        if(self.typing() || s->detail==0 || !s->summary) return false;
        const int last=s->detail==1 ? static_cast<int>(s->summary->contributions.size())-1 : 30;
        if(event==Event::Home) s->scroll=0;
        else if(event==Event::End) s->scroll=last;
        else if(event==Event::PageDown) s->scroll=std::min(last,s->scroll+3);
        else if(event==Event::PageUp) s->scroll=std::max(0,s->scroll-3);
        else return false;
        return true;
    });
}
} // namespace risktree::ui
