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
double percent(std::string_view text) {
    if(text.starts_with('+') && text.size()>1 && text[1]!='-' && text[1]!='+') text.remove_prefix(1);
    double value=0;const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value);
    if(parsed.ec!=std::errc{} || parsed.ptr!=text.data()+text.size() || !std::isfinite(value))
        throw std::invalid_argument("Enter a finite percentage without spaces");
    return value/100;
}
std::string rateLabel(double rate) {
    if(std::abs(rate)>std::numeric_limits<double>::max()/100) return displayNumber(rate)+tr(" (fraction)");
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
    std::shared_ptr<const ScenarioResult> custom;
    std::size_t revision=0;
    std::optional<ScenarioEngine> engine;
    std::optional<ScenarioResult> baseResult,result;
    std::optional<ScenarioSummary> summary;
    std::vector<PricePoint> past;
    std::vector<WhatIfCurvePoint> curve;
    std::vector<std::weak_ptr<ftxui::ComponentBase>> controls;
    std::weak_ptr<ftxui::ComponentBase> input;
    std::vector<PriceTargets> targets;
    struct CustomInputs {
        int pattern;
        std::vector<std::string> rates;
        std::vector<PriceTargets> targets;
    };
    std::optional<CustomInputs> customInputs;
    static bool hasTargets(const PriceTargets& entries) {
        return std::any_of(entries.begin(),entries.end(),[](const auto& price){return price.has_value();});
    }
    ScenarioResult withTargets(const ScenarioResult& base, const std::vector<PriceTargets>& edits) const {
        auto edited=base;
        for(std::size_t i=0;i<edits.size();++i)
            if(hasTargets(edits[i]))edited.replacePath(tickers[i],edits[i]);
        return edited;
    }
    // Prices are aligned by holding and common observation, independent of the ledger.
    std::vector<std::vector<double>> original,assumed;
    std::vector<double> quantities;
    SegmentTree pastRisk;
    std::optional<double> dragOriginal;
    int dragY=0;
    bool moved=false;
    ftxui::Box previousBox,nextBox;
    ftxui::Box priceBox,valueBox,homeBox,deleteBox,resetBox;
    int day=0, start=0, end=0, hover=0;
    bool dragging=false,example=true,zoom=false;
    ftxui::Box zoomBox;
    ftxui::CapturedMouse capture;
    double low=0,high=1;
    std::string exact;
    std::weak_ptr<ftxui::ComponentBase> targetInput;
};
WhatIfScreen::WhatIfScreen(const AppController& app):impl_(std::make_shared<Impl>(app)) {refresh();}
void WhatIfScreen::refresh() {
    auto& s=*impl_;s.engine.reset();s.baseResult.reset();s.result.reset();s.summary.reset();s.curve.clear();s.tickers.clear();s.rates.clear();s.past.clear();
    s.custom.reset();s.customInputs.reset();s.revision=s.app.state().revision;
    s.dragOriginal.reset();endDrag();s.zoom=false;s.original.clear();s.assumed.clear();s.quantities.clear();s.pastRisk={};
    s.preset=1;s.pattern=0;s.ticker=0;s.detail=0;s.scroll=0;s.rateText="0";s.example=s.app.state().exampleData;
    try {
        if(!s.app.state().historical) {s.feedback="No holdings/common history; load portfolio first";return;}
        s.targets.assign(s.app.state().portfolio.size(),{});
        s.day=0; s.dragging=false; s.exact.clear();
        s.engine.emplace(s.app.state().portfolio,s.app.state().history);
        for(const auto& holding:s.app.state().portfolio.positions()) {
            s.tickers.push_back(holding.ticker);s.rates.push_back("0");s.quantities.push_back(holding.quantity);
        }
        const auto& values=s.app.state().valueCurve;

        s.start=std::max(0,static_cast<int>(values.size())-11);
        s.hover=static_cast<int>(values.size())-1;
        s.past=values;
        std::vector<double> totals;
        for(const auto& point:values)totals.push_back(point.close);
        s.pastRisk=SegmentTree(totals);
        for(const auto& ticker:s.tickers) {
            const auto& history=s.app.state().history;
            const auto series=std::find_if(history.begin(),history.end(),[&](const auto& item){return item.ticker()==ticker;});
            auto& row=s.original.emplace_back();
            for(const auto& point:values)row.push_back(series->at(series->findDate(point.date).value()).close);
        }
        s.assumed=s.original;
        (void)apply();
    } catch(const std::exception& e) {s.feedback="Error: "+std::string(e.what());}
}
bool WhatIfScreen::setPreset(ScenarioPreset preset) {
    auto& s=*impl_;s.preset=static_cast<int>(preset);
    s.targets.assign(s.tickers.size(),{});
    if(preset==ScenarioPreset::Custom && s.customInputs) {
        s.pattern=s.customInputs->pattern;
        s.rates=s.customInputs->rates;
        s.targets=s.customInputs->targets;
        s.rateText=s.rates[s.ticker];
    } else if(s.preset>=0 && s.preset<3) {
        const std::string value=s.preset==0 ? "10" : s.preset==1 ? "0" : "-20";
        for(auto& rate:s.rates) rate=value;
        s.rateText=value;
    }
    return apply();
}
bool WhatIfScreen::setPattern(ScenarioPattern pattern) {impl_->targets.assign(impl_->tickers.size(),{});impl_->pattern=static_cast<int>(pattern);return apply();}
void WhatIfScreen::selectTicker(std::size_t index) {
    auto& s=*impl_;if(index>=s.tickers.size()) throw std::out_of_range("Unknown ticker selection");
    s.ticker=static_cast<int>(index);s.rateText=s.rates[index];s.scroll=0;
}
bool WhatIfScreen::setChange(std::string_view ticker,std::string value) {
    auto& s=*impl_;
    for(std::size_t i=0;i<s.tickers.size();++i) if(s.tickers[i]==ticker) {
        s.targets[i]={};s.rates[i]=std::move(value);s.preset=3;if(i==static_cast<std::size_t>(s.ticker)) s.rateText=s.rates[i];return apply();
    }
    s.result.reset();s.summary.reset();s.curve.clear();s.feedback="Error: Unknown change ticker";return false;
}
bool WhatIfScreen::apply() {
    auto& s=*impl_;s.baseResult.reset();s.result.reset();s.summary.reset();s.curve.clear();s.scroll=0;
    try {
        if(!s.engine) {s.feedback="No holdings/common history; load portfolio first";return false;}
        if(s.preset<0 || s.preset>3 || s.pattern<0 || s.pattern>2) throw std::invalid_argument("Invalid scenario selection");
        std::vector<ScenarioChange> changes;
        if(s.preset==3) for(std::size_t i=0;i<s.tickers.size();++i) changes.push_back({s.tickers[i],percent(s.rates[i])});
        auto base=s.engine->generate(static_cast<ScenarioPreset>(s.preset),static_cast<ScenarioPattern>(s.pattern),changes);
        auto generated=s.withTargets(base,s.targets);
        s.baseResult=std::move(base);
        auto summary=generated.summary();
        for(const auto& point:s.past) s.curve.push_back({point.date,point.close,false});
        for(std::size_t day=1;day<generated.values().size();++day) {
            const auto& point=generated.values().at(day);s.curve.push_back({point.date,point.close,true});
        }
        s.result=std::move(generated);s.summary=std::move(summary);
        if(s.preset==3) {
            auto custom=std::make_shared<const ScenarioResult>(*s.result);
            s.customInputs=Impl::CustomInputs{s.pattern,s.rates,s.targets};
            s.custom=std::move(custom);
        }
        s.feedback="Assumptions only. Fixed holdings; no fees/taxes/dividends.";return true;
    } catch(const std::exception& e) {s.feedback="Error: "+std::string(e.what());return false;}
}
bool WhatIfScreen::setTarget(int day,std::optional<double> price) {
    auto& s=*impl_;
    if(!s.result || day<1 || day>30) return false;
    try {
        if(!price && !s.targets[s.ticker][day])return true;
        auto targets=s.targets;
        targets[s.ticker][day]=price;
        auto result=s.withTargets(*s.baseResult,targets);
        auto summary=result.summary();
        auto custom=std::make_shared<const ScenarioResult>(result);
        s.customInputs=Impl::CustomInputs{s.pattern,s.rates,targets};
        s.targets=std::move(targets);
        s.result=std::move(result);
        s.summary=std::move(summary);
        s.preset=3;
        s.custom=std::move(custom);
        for(std::size_t d=1;d<=30;++d)
            s.curve[s.past.size()+d-1].value=s.result->values().at(d).close;
        s.feedback="Target applied";
        return true;
    } catch(const std::exception& error) {
        s.feedback=std::string("Error: ")+error.what();
        return false;
    }
}
bool WhatIfScreen::setPastPrice(std::size_t index,std::optional<double> price) {
    auto& s=*impl_;
    if(!s.result || s.past.empty() || index>=s.past.size()-1)return false;
    const double close=price.value_or(s.original[s.ticker][index]);
    try {
        if(!std::isfinite(close) || close<=0)throw std::invalid_argument("Price must be finite and positive");
        double total=0;
        for(std::size_t i=0;i<s.assumed.size();++i) {
            const double value=(i==std::size_t(s.ticker)?close:s.assumed[i][index])*s.quantities[i];
            if(value<=0 || !std::isfinite(value))throw std::overflow_error("Portfolio arithmetic overflow");
            total+=value;
        }
        s.pastRisk.update(index,total);
        s.assumed[s.ticker][index]=close;
        s.past[index].close=total;s.curve[index].value=total;
        s.feedback="Target applied";return true;
    } catch(const std::exception& e){s.feedback="Error: "+std::string(e.what());return false;}
}
double WhatIfScreen::pastDrawdown() const {
    const auto& tree=impl_->pastRisk;
    return tree.empty()?0:tree.query(0,tree.size())->maxDrawdown;
}
bool WhatIfScreen::cancelHistoricalDrag() {
    auto& s=*impl_;
    if(!s.dragging || !s.dragOriginal)return false;
    setPastPrice(s.hover,s.dragOriginal);
    s.dragOriginal.reset();s.dragging=false;s.capture.reset();
    s.feedback="Cancelled";return true;
}
std::shared_ptr<const ScenarioResult> WhatIfScreen::latestCustom() const {
    return impl_->revision==impl_->app.state().revision ? impl_->custom : nullptr;
}
bool WhatIfScreen::typing() const {const auto input=impl_->input.lock();const auto exact=impl_->targetInput.lock();return (input && input->Focused()) || (exact && exact->Focused());}
const std::string& WhatIfScreen::feedback() const {return impl_->feedback;}
const std::optional<ScenarioResult>& WhatIfScreen::result() const {return impl_->result;}
const std::optional<ScenarioSummary>& WhatIfScreen::summary() const {return impl_->summary;}
const std::vector<WhatIfCurvePoint>& WhatIfScreen::curve() const {return impl_->curve;}
ftxui::Element WhatIfScreen::renderOverview(int width,int available) const {
    using namespace ftxui;const auto& s=*impl_;
    if(!s.summary) return paragraph(tr("No valid scenario. ")+localizedStatus(s.feedback))|color(theme::warning);
    const auto& r=*s.summary;
    const int columns=std::clamp(width-4,4,200),height=std::max(2,available-6);
    LineChart chart(columns,height);
    double low=s.curve.front().value,high=low;
    for(const auto& p:s.curve) {low=std::min(low,p.value);high=std::max(high,p.value);}
    int boundary=0;
    std::vector<LineChart::Sample> samples;
    for(std::size_t i=0;i<s.curve.size();++i) {
        const auto& p=s.curve[i];
        if(!p.future)boundary=std::lround(double(i)*(columns-1)/(s.curve.size()-1));
        samples.push_back({high>low ? (p.value-low)/(high-low) : 0.5,p.future ? theme::future : theme::history});
    }
    chart.curve(samples);
    std::string marks(static_cast<std::size_t>(columns),' ');marks[static_cast<std::size_t>(boundary)]='|';
    const auto& risk=r.risk;
    return vbox({text(tr("Before ")+displayNumber(r.before.totalValue)+tr(" -> After ")+displayNumber(r.after.totalValue)),
        text(tr("Change ")+displayNumber(r.valueChange)+tr(" | Return ")+rateLabel(r.returnRate))|color(r.valueChange<0 ? theme::loss : theme::gain),
        text(tr("Past assumed MDD")+": "+rateLabel(pastDrawdown())+"   "+tr("Future MDD")+": "+rateLabel(risk.maxDrawdown)),
        chart.render(),text(marks),
        text(s.curve.front().date+"   | "+tr("Boundary ")+s.result->values().at(0).date+"   "+s.curve.back().date)});
}
void WhatIfScreen::endDrag() {if(!cancelHistoricalDrag()){impl_->dragging=false;impl_->capture.reset();}}
ftxui::Element WhatIfScreen::timeline(int width,int rows,bool showValueCurve) const {
    using namespace ftxui;
    auto& s=*impl_;
    if(!s.summary) return paragraph(tr("No valid scenario. ")+localizedStatus(s.feedback));
    const auto& series=s.result->prices()[s.ticker];
    const int baseline=static_cast<int>(s.past.size())-1;
    s.end=std::min(s.start+40,baseline+30);
    const auto priceAt=[&](int index) {
        if(index>=baseline) return series.at(index-baseline).close;
        return s.assumed[s.ticker][index];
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
        LineChart chart(cells,height);
        std::vector<LineChart::Sample> samples;
        for(int i=s.start;i<=s.end;++i)
            samples.push_back({high>low ? std::clamp((value(i)-low)/(high-low),0.0,1.0) : 0.5,
                i>baseline ? theme::future : theme::history,price && (i>baseline ? bool(s.targets[s.ticker][i-baseline])
                    : s.assumed[s.ticker][i]!=s.original[s.ticker][i])});
        chart.curve(samples);
        return chart.render()|reflect(price ? s.priceBox : s.valueBox);
    };
    const auto& m=*s.summary;
    const int i=std::clamp(s.hover,s.start,s.end);
    std::string axis(cells,' ');
    for(int d=std::max(s.start,baseline);d<=s.end;++d) {
        if(d!=baseline && !s.targets[s.ticker][d-baseline])continue;
        int col=std::lround(double(d-s.start)*(cells-1)/std::max(1,s.end-s.start));
        axis[col]=d==baseline ? '|' : '*';
    }
    Elements panels{text(series.ticker()+tr("   |   Price   |   history / assumed future"))|bold,
        plot(true,rows),text(axis)|color(theme::future),text(s.curve[i].date+(i<baseline ? "   "+tr("Original close")+" "+displayNumber(s.original[s.ticker][i]) : "")+tr("   Price ")+displayNumber(priceAt(i))+tr("   Portfolio ")+displayNumber(s.curve[i].value)),
    };
    if(showValueCurve)panels.push_back(plot(false,std::max(2,rows/2)));
    else s.valueBox={0,-1,0,-1};
    panels.push_back(
        text(tr("Before ")+displayNumber(m.before.totalValue)+tr(" -> After ")+displayNumber(m.after.totalValue)+tr("   P/L change ")+displayNumber(m.valueChange)));
    panels.push_back(text(tr("Return ")+rateLabel(m.returnRate)+tr("   Future MDD ")+rateLabel(m.risk.maxDrawdown)+tr("   Boundary ")+series.at(0).date));
    return vbox(std::move(panels));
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
        if(!s->result || s->exact.empty() || s->day==0) return;
        try {
            const bool relative=s->exact.back()=='%';
            std::string value=relative ? s->exact.substr(0,s->exact.size()-1) : s->exact;
            if(value.starts_with('+')) value.erase(0,1);
            double price=0;
            auto parsed=std::from_chars(value.data(),value.data()+value.size(),price);
            if(parsed.ec!=std::errc{} || parsed.ptr!=value.data()+value.size())
                throw std::invalid_argument("Enter a price or percentage");
            if(s->day<0) {
                const auto index=static_cast<int>(s->past.size())-1+s->day;
                if(relative)price=s->original[s->ticker][index]*(1+price/100);
                self.setPastPrice(index,price);
            } else {
                if(relative)price=s->result->prices()[s->ticker].at(0).close*(1+price/100);
                self.setTarget(s->day,price);
            }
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
        if(s->detail==0 || !s->summary) body=self.timeline(terminalSize.dimx,terminalSize.dimy<26 ? std::max(4,terminalSize.dimy-16) :
            std::clamp((terminalSize.dimy-16)*2/3,5,18),terminalSize.dimy>=26);
        else if(s->detail==3) body=self.renderOverview(terminalSize.dimx,terminalSize.dimy-10);
        else {
            Elements lines;
            if(s->detail==1) for(std::size_t i=0;i<s->summary->contributions.size();++i) {
                const auto& c=s->summary->contributions[i];
                auto line=paragraph(c.ticker+tr(" | change ")+displayNumber(c.valueChange)+tr(" | contribution ")+rateLabel(c.returnContribution));
                if(i==static_cast<std::size_t>(s->scroll)) line=line|focus;
                lines.push_back(line);
            } else for(std::size_t day=0;day<=30;++day) {
                auto line=paragraph(s->result->values().at(day).date+tr(" | price ")+displayNumber(s->result->prices()[static_cast<std::size_t>(s->ticker)].at(day).close)+
                    tr(" | value ")+displayNumber(s->result->values().at(day).close));
                if(day==static_cast<std::size_t>(s->scroll)) line=line|focus;
                lines.push_back(line);
            }
            body=vbox(std::move(lines))|vscroll_indicator|frame|flex;
        }
        const int baseline=static_cast<int>(s->past.size())-1;
        const bool past=s->day<0 && baseline+s->day>=0;
        const bool edited=past ? s->assumed[s->ticker][baseline+s->day]!=s->original[s->ticker][baseline+s->day] :
            s->day>0 && bool(s->targets[s->ticker][s->day]);
        auto arrow=[](const std::string& label,bool enabled,Box& box) {
            return text(label)|color(enabled ? theme::history : theme::grid)|reflect(box);
        };
        return vbox({hbox({text(tr("What-if Simulator | ")+std::string(s->example ? tr("SYNTHETIC EXAMPLE") : tr("imported data")))|bold,
                filler(),text(language()==Language::Korean ? "가상 경로 · 예측 아님" : "NOT A FORECAST")|color(theme::warning)}),
            presets->Render()|xframe,
            patterns->Render()|xframe,hbox({tickers->Render()|xframe|flex,text(tr(" Preset %: ")),rate->Render()|size(WIDTH,EQUAL,12)}),
            details->Render(),body|flex,
            hbox({arrow(tr("< Prev "),s->day> -baseline,s->previousBox),
                text(!s->result || s->past.empty() ? "" : s->day<=0 ? s->past[baseline+s->day].date : s->result->values().at(s->day).date),
                arrow(tr(" Next >"),s->day<30,s->nextBox),
                text(past ? tr("Assumed close") : ""),exact->Render()|size(WIDTH,EQUAL,10),
                s->detail==0 ? text(tr("  [Today]"))|reflect(s->homeBox) : text(""),
                text(tr("  [Undo day]"))|color(edited ? theme::history : theme::grid)|reflect(s->deleteBox),text(tr("  [Reset]"))|reflect(s->resetBox)}),
            hbox({leave->Render(),text(language()==Language::Korean ? " [Z] 확대" : " [Z] Zoom")|reflect(s->zoomBox),text("   "+localizedStatus(s->feedback))}),
            text(s->day==0 ? tr("Base date fixed | Enter applies, Tab moves focus") : tr("100 = price 100 | -10% = original price minus 10%"))})|border|color(theme::ink)|bgcolor(theme::paper)|selectionStyleReset;
    });
    return CatchEvent(renderer,[s,self](Event event) mutable {
        if(event==Event::Escape && self.cancelHistoricalDrag())return true;
        if(s->dragging && !event.is_mouse())return true;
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
            if(s->day!=0 && ((!s->zoom && press && s->deleteBox.Contain(event.mouse().x,event.mouse().y)) || (shortcut && event==Event::Delete)))
                return s->day<0 ? self.setPastPrice(baseline+s->day,{}) : self.setTarget(s->day,{});
            if(shortcut && event==Event::Character('p') && baseline>0) {
                s->day=-1;s->hover=baseline-1;s->start=maxStart;s->exact.clear();return true;
            }
            if(shortcut && event==Event::Character('f')) {
                s->day=1;s->hover=baseline+1;s->start=maxStart;s->exact.clear();return true;
            }
            const bool prev=(shortcut && event==Event::Character('[')) ||
                (!s->zoom && press && s->previousBox.Contain(event.mouse().x,event.mouse().y));
            const bool next=(shortcut && event==Event::Character(']')) ||
                (!s->zoom && press && s->nextBox.Contain(event.mouse().x,event.mouse().y));
            if(prev || next) {
                int delta=next ? 1 : -1;
                s->day=std::clamp(s->day+delta,-baseline,30);
                s->hover=baseline+s->day;s->start=std::clamp(s->hover-20,0,maxStart);s->exact.clear();return true;
            }
            if(s->detail==0 && event.is_mouse()) {
                const auto m=event.mouse();
                const bool price=s->priceBox.Contain(m.x,m.y);
                const bool over=price || s->valueBox.Contain(m.x,m.y);
                if(!s->dragging && over && (m.button==Mouse::WheelUp || m.button==Mouse::WheelDown)) {
                    s->start=std::clamp(s->start+(m.button==Mouse::WheelUp ? -5 : 5),0,maxStart);
                    return true;
                }
                if(!s->zoom && press && s->homeBox.Contain(m.x,m.y)) {s->day=0;s->hover=baseline;s->exact.clear();s->start=maxStart;return true;}
                const bool release=s->dragging && m.motion==Mouse::Released;
                if(over || s->dragging) {
                    auto& box=price || s->dragging ? s->priceBox : s->valueBox;
                    const double x=double(m.x-box.x_min)/std::max(1,box.x_max-box.x_min);
                    if(!s->dragging)s->hover=s->start+static_cast<int>(std::lround(std::clamp(x,0.0,1.0)*(s->end-s->start)));
                    if(!s->dragging && press && price && s->hover!=baseline) {
                        s->day=s->hover-baseline;s->exact.clear();s->dragY=m.y;s->moved=false;
                        if(s->day<0)s->dragOriginal=s->assumed[s->ticker][s->hover];
                        if(auto* app=App::Active()) s->capture=app->CaptureMouse();
                        s->dragging=true;
                    }
                    if(s->dragging) {
                        const double t=double(box.y_max-m.y)/std::max(1,box.y_max-box.y_min);
                        const double close=std::lerp(s->low,s->high,std::clamp(t,0.0,1.0));
                        if(s->day>0)self.setTarget(s->day,close);
                        else {
                            s->moved|=m.y!=s->dragY;
                            if(s->moved)self.setPastPrice(baseline+s->day,close);
                        }
                        s->hover=baseline+s->day;
                        if(release){s->dragOriginal.reset();self.endDrag();}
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
