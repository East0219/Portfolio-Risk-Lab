#include "Language.hpp"
#include "ui/ScenarioComparisonScreen.hpp"
#include "ui/Charts.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>

namespace risktree::ui {
using namespace ftxui;
namespace {
std::string rate(double fraction) {
    if(std::abs(fraction)>std::numeric_limits<double>::max()/100) return displayNumber(fraction)+"x";
    return displayNumber(fraction*100)+"%";
}
Color seriesColor(const std::string& name) {
    if(name=="Custom") return theme::gain;
    if(name=="Neutral") return theme::ink;
    return name=="Optimistic" ? theme::history : theme::future;
}
Element metricRow(std::vector<std::string> cells, Color ink,int width) {
    Elements row;
    const int column=(width-12)/5;
    for(std::size_t i=0;i<cells.size();++i)
        row.push_back(text(std::move(cells[i]))|size(WIDTH,EQUAL,i==0 ? 12 : column));
    return hbox(std::move(row))|color(ink);
}
}
struct ScenarioComparisonScreen::State {
    explicit State(const AppController& source):app(source) {}
    const AppController& app;
    std::size_t revision=0;
    int date=0,selected=0,scroll=0;
    std::optional<ScenarioComparison> comparison;
    std::vector<std::string> names;
    std::shared_ptr<const ScenarioResult> custom;
    void latest(int index) {
        const auto& data=app.state();
        if(!custom){publish(data.comparison,index);return;}
        auto scenarios=data.scenarios;
        scenarios.push_back({"Custom",*custom});
        publish(ScenarioComparator::compare(scenarios),index);
    }
    std::string error;

    void publish(std::optional<ScenarioComparison> next,int index) {
        std::string selectedName;
        if(comparison && !comparison->rows.empty())selectedName=comparison->rows[selected].name;
        comparison=std::move(next);date=index;scroll=0;error.clear();names.clear();
        if(comparison) for(const auto& row:comparison->rows) names.push_back(tr(row.name));
        selected=0;
        if(comparison)for(std::size_t i=0;i<comparison->rows.size();++i)
            if(comparison->rows[i].name==selectedName)selected=static_cast<int>(i);
    }
    void moveDate(int delta) {
        const auto& data=app.state();
        if(data.valueCurve.empty()) return;
        const int last=static_cast<int>(data.valueCurve.size())-1;
        const int next=std::clamp(date+delta,0,last);
        if(next==date) return;
        if(next==last) {latest(next);return;}
        try {
            const auto& base=data.valueCurve[next].date;
            std::vector<PriceQuote> quotes;
            for(const auto& series:data.history) if(data.portfolio.find(series.ticker())) {
                quotes.push_back({series.ticker(),series.at(series.findDate(base).value()).close});
            }
            ScenarioEngine engine(data.portfolio,quotes,base);
            publish(ScenarioComparator::compare(defaultScenarios(engine)),next);
        } catch(const std::exception& e) {error=e.what();}
    }
};
ScenarioComparisonScreen::ScenarioComparisonScreen(const AppController& app):state_(std::make_shared<State>(app)) {refresh();}
void ScenarioComparisonScreen::refresh(std::shared_ptr<const ScenarioResult> custom) {
    auto& s=*state_;
    const int last=std::max(0,static_cast<int>(s.app.state().valueCurve.size())-1);
    const bool dataChanged=s.revision!=s.app.state().revision;
    const bool customChanged=s.custom!=custom;
    s.custom=std::move(custom);
    if(dataChanged || (customChanged && s.date==last)) s.latest(last);
    else if(s.comparison) for(std::size_t i=0;i<s.names.size();++i)s.names[i]=tr(s.comparison->rows[i].name);
    s.revision=s.app.state().revision;
}
Component ScenarioComparisonScreen::component(std::function<Dimensions()> dimensions) {
    auto s=state_;
    auto previous=Button("<",[s]{s->moveDate(-1);},ButtonOption::Ascii());
    auto next=Button(">",[s]{s->moveDate(1);},ButtonOption::Ascii());
    MenuOption option=MenuOption::Horizontal();
    option.on_change=[s]{s->scroll=0;};
    auto scenarios=Menu(&s->names,&s->selected,option);
    auto controls=Container::Horizontal({previous,next,scenarios});
    auto rendered=Renderer(controls,[s,previous,next,scenarios,dimensions] {
        if(!s->comparison) return text(tr("Scenario Comparison | No common portfolio history"))|border;
        const auto& comparison=*s->comparison;
        const auto& selected=comparison.rows[s->selected];
        const int width=std::clamp(dimensions().dimx-3,4,240);
        const int height=std::clamp(dimensions().dimy-15,2,12);
        const double low=*comparison.graphMin,high=*comparison.graphMax;
        LineChart chart(width,height);
        Elements table{metricRow({tr("Scenario"),tr("Final value"),tr("Cost P/L"),tr("Change"),tr("Return"),tr("MDD")},theme::ink,width)|bold};
        for(const auto& row:comparison.rows) {
            const auto& m=row.summary;
            auto ink=seriesColor(row.name);
            table.push_back(metricRow({tr(row.name),displayNumber(m.after.totalValue),displayNumber(m.after.profitLoss),
                displayNumber(m.valueChange),rate(m.returnRate),rate(m.risk.maxDrawdown)},ink,width));
            std::vector<LineChart::Sample> samples;
            for(const auto& point:row.curve)
                samples.push_back({high>low ? (point.close-low)/(high-low) : 0.5,ink});
            chart.curve(samples);
        }
        Elements items;
        for(std::size_t i=0;i<selected.summary.contributions.size();++i) {
            const auto& c=selected.summary.contributions[i];
            auto item=text(c.ticker+"    "+displayNumber(c.valueChange)+"    "+rate(c.returnContribution));
            items.push_back(static_cast<int>(i)==s->scroll ? item|focus : item);
        }
        return vbox({text(tr("Scenario Comparison  |  30-day assumptions"))|bold,
            hbox({text(tr("Base ")),previous->Render(),text(" "+comparison.dates.front()+" "),next->Render(),
                text(s->app.state().exampleData ? tr("   Synthetic example") : tr("   Imported data"))}),
            vbox(std::move(table)),chart.render(),
            text(tr("Value in portfolio currency   ")+displayNumber(low)+" .. "+displayNumber(high)+tr("   |   End ")+comparison.dates.back()),
            hbox({text(tr("Contributions   ")),scenarios->Render()}),
            vbox(std::move(items))|vscroll_indicator|yframe|flex,
            text(s->error.empty() ? tr("Tab: date / scenario   |   PgUp/PgDn: contributions") : localizedStatus(s->error))})|bgcolor(theme::card)|border;
    });
    return CatchEvent(rendered,[s](Event event) {
        if(!s->comparison) return false;
        if(event!=Event::PageDown && event!=Event::PageUp && event!=Event::Home && event!=Event::End) return false;
        int last=static_cast<int>(s->comparison->rows[s->selected].summary.contributions.size())-1;
        if(event==Event::Home) s->scroll=0;
        else if(event==Event::End) s->scroll=last;
        else s->scroll=std::clamp(s->scroll+(event==Event::PageDown ? 3 : -3),0,last);
        return true;
    });
}
}
