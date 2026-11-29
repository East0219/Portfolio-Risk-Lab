#include "ui/WhatIfScreen.hpp"
#include "ui/AppTerminal.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <source_location>
namespace {
int checks=0;
void check(bool ok,std::source_location where=std::source_location::current()) {++checks;if(!ok) throw std::runtime_error("WhatIfScreen check "+std::to_string(checks)+" at line "+std::to_string(where.line()));}
void checkNear(double a,double b) {check(std::abs(a-b)<=1e-10*(1+std::abs(b)));}
}
void runWhatIfScreenTests() {
    using namespace risktree;using namespace risktree::ui;using namespace ftxui;
    AppController app;
    const Portfolio portfolio{{{"A",2,8},{"B",1,18}}};
    const std::vector<PriceSeries> prices{
        PriceSeries{"A",{{"2024-02-27",9},{"2024-02-28",10},{"2024-03-01",999}}},
        PriceSeries{"B",{{"2024-02-27",19},{"2024-02-28",20}}}};
    check(app.replaceData(portfolio,prices));
    WhatIfScreen screen(app);check(screen.result().has_value());
    checkNear(screen.summary()->before.totalValue,40);checkNear(screen.summary()->after.totalValue,40);
    check(screen.result()->values().at(0).date=="2024-02-28" && screen.result()->values().at(1).date=="2024-02-29");
    check(screen.setPastPrice(0,100));checkNear(screen.curve()[0].value,219);
    check(screen.setPastPrice(0,90));checkNear(screen.curve()[0].value,199);
    checkNear(screen.pastDrawdown(),1-40./199);
    checkNear(app.state().history.front().at(0).close,9);checkNear(app.state().valueCurve[0].close,37);
    check(!screen.setPastPrice(1,80));check(!screen.setPastPrice(0,-1));checkNear(screen.curve()[0].value,199);
    check(screen.setPastPrice(0,{}));checkNear(screen.curve()[0].value,37);
    const ScenarioEngine engine(portfolio,prices);
    for(const auto preset:{ScenarioPreset::Optimistic,ScenarioPreset::Neutral,ScenarioPreset::Pessimistic})
        for(const auto pattern:{ScenarioPattern::Trend,ScenarioPattern::CrashRecovery,ScenarioPattern::Oscillating}) {
            check(screen.setPreset(preset));check(screen.setPattern(pattern));
            const auto expected=engine.generate(preset,pattern);const auto summary=expected.summary();
            checkNear(screen.summary()->after.totalValue,summary.after.totalValue);checkNear(screen.summary()->risk.maxDrawdown,summary.risk.maxDrawdown);
            for(std::size_t d=0;d<=30;++d) checkNear(screen.result()->values().at(d).close,expected.values().at(d).close);
            const auto& curve=screen.curve();check(curve.size()==32 && !curve[1].future && curve[2].future);
            check(curve[1].date=="2024-02-28" && curve[2].date=="2024-02-29");
            for(std::size_t i=1;i<curve.size();++i) check(curve[i-1].date<curve[i].date);
        }
    check(screen.setPreset(ScenarioPreset::Neutral));check(screen.setPattern(ScenarioPattern::Trend));
    check(screen.setChange("A","-20"));check(screen.setChange("B","10"));
    const auto custom=engine.generate(ScenarioPreset::Custom,ScenarioPattern::Trend,{{"A",-0.2},{"B",0.1}});
    checkNear(screen.summary()->after.totalValue,38);checkNear(screen.summary()->valueChange,-2);
    checkNear(screen.summary()->contributions[0].valueChange,-4);checkNear(screen.summary()->contributions[1].valueChange,2);
    checkNear(screen.summary()->risk.maxDrawdown,custom.summary().risk.maxDrawdown);
    check(screen.setPreset(ScenarioPreset::Neutral));
    check(screen.setTarget(10,8.0));
    checkNear(screen.result()->prices()[0].at(5).close,9);
    checkNear(screen.result()->prices()[0].at(2).close,9.792);
    checkNear(screen.result()->prices()[0].at(25).close,8);
    check(screen.setTarget(30,10));
    checkNear(screen.result()->prices()[0].at(20).close,9);
    checkNear(screen.summary()->risk.maxDrawdown,0.1);
    checkNear(screen.summary()->after.totalValue,40);
    check(!screen.setTarget(30,std::numeric_limits<double>::max()));
    checkNear(screen.summary()->after.totalValue,40);
    const auto saved=screen.latestCustom();
    check(bool(saved));
    const auto compared=ScenarioComparator::compare({{"Custom",*saved}}).rows.front();
    checkNear(compared.summary.after.totalValue,screen.summary()->after.totalValue);
    checkNear(compared.summary.risk.maxDrawdown,screen.summary()->risk.maxDrawdown);
    for(std::size_t i=0;i<compared.curve.size();++i)checkNear(compared.curve[i].close,screen.result()->values().at(i).close);
    screen.selectTicker(1);
    check(screen.setTarget(20,21));
    checkNear(screen.result()->prices()[0].at(10).close,8);
    screen.selectTicker(0);
    check(screen.setTarget(10,{}));
    checkNear(screen.result()->prices()[0].at(10).close,10);
    checkNear(screen.result()->prices()[1].at(20).close,21);
    check(screen.setChange("A","-20"));check(screen.setChange("B","10"));
    const auto preserved=*screen.result();
    const auto customBeforePreset=screen.latestCustom();
    check(screen.setPreset(ScenarioPreset::Optimistic));checkNear(preserved.summary().after.totalValue,38);
    check(screen.setPreset(ScenarioPreset::Neutral));checkNear(screen.summary()->after.totalValue,40);
    check(app.state().portfolio.at(0).quantity==2 && app.state().history[0].at(1).close==10);
    check(screen.latestCustom()==customBeforePreset);
    check(screen.setPreset(ScenarioPreset::Custom));
    checkNear(screen.summary()->after.totalValue,38);
    {
        WhatIfScreen retained(app);
        check(retained.setPreset(ScenarioPreset::Pessimistic));
        check(retained.setPattern(ScenarioPattern::CrashRecovery));
        const auto baseline=*retained.result();
        check(retained.setTarget(30,7.0));
        const auto customResult=retained.latestCustom();
        check(retained.setPreset(ScenarioPreset::Optimistic));
        check(retained.setPattern(ScenarioPattern::Oscillating));
        check(retained.setPreset(ScenarioPreset::Custom));
        for(std::size_t day=0;day<=30;++day)
            checkNear(retained.result()->values().at(day).close,customResult->values().at(day).close);
        checkNear(retained.summary()->risk.maxDrawdown,customResult->summary().risk.maxDrawdown);
        check(retained.setTarget(30,{}));
        for(std::size_t day=0;day<=30;++day)
            checkNear(retained.result()->values().at(day).close,baseline.values().at(day).close);
        check(retained.setChange("A","+10"));
        checkNear(retained.result()->prices().front().at(30).close,11);
        check(!retained.setChange("A","+-10"));
    }
    for(const auto& bad:{"-100","-101","nan","inf","","1x"," 10"}) {
        const auto lastValid=screen.latestCustom();
        check(!screen.setChange("A",bad));check(screen.latestCustom()==lastValid);check(!screen.result() && !screen.summary() && screen.curve().empty());
        check(screen.feedback().find("Error:")!=std::string::npos);
        check(screen.setChange("A","0"));
    }
    for(const auto preset:{ScenarioPreset::Optimistic,ScenarioPreset::Pessimistic,ScenarioPreset::Custom}) {
        check(screen.setPreset(preset));
        check(screen.setPattern(ScenarioPattern::CrashRecovery));
        const auto original=*screen.result();
        check(screen.setTarget(10,8));
        check(screen.setTarget(15,9));
        screen.selectTicker(1);
        check(screen.setTarget(20,21));
        screen.selectTicker(0);
        check(screen.setTarget(10,{}));
        checkNear(screen.result()->prices()[0].at(15).close,9);
        check(screen.setTarget(15,{}));
        for(std::size_t d=0;d<31;++d)checkNear(screen.result()->prices()[0].at(d).close,original.prices()[0].at(d).close);
        checkNear(screen.result()->prices()[1].at(20).close,21);
        screen.selectTicker(1);
        check(screen.setTarget(20,{}));
        for(std::size_t d=0;d<31;++d)checkNear(screen.result()->prices()[1].at(d).close,original.prices()[1].at(d).close);
        checkNear(screen.summary()->after.totalValue,original.summary().after.totalValue);
        checkNear(screen.summary()->risk.maxDrawdown,original.summary().risk.maxDrawdown);
        checkNear(screen.latestCustom()->summary().after.totalValue,original.summary().after.totalValue);
        screen.selectTicker(0);
    }
    check(screen.setPattern(ScenarioPattern::Trend));
    check(!screen.setChange("UNKNOWN","10"));check(screen.setPreset(ScenarioPreset::Neutral));
    bool back=false;auto component=screen.component([&]{back=true;},[]{return Dimensions{80,20};});component->TakeFocus();
    component->OnEvent(Event::Tab);component->OnEvent(Event::Tab);component->OnEvent(Event::Tab);check(screen.typing());
    component->OnEvent(Event::End);component->OnEvent(Event::Character('x'));check(!screen.summary());
    component->OnEvent(Event::Backspace);check(screen.summary().has_value());
    check(component->OnEvent(Event::Return));check(screen.summary().has_value());
    component->OnEvent(Event::Tab);check(!screen.typing());
    const auto render=[&]{auto canvas=Screen::Create(Dimension::Fixed(80),Dimension::Fixed(20));Render(canvas,component->Render());return canvas.ToString();};
    const auto overview=render();
    check(overview.find("NOT A FORECAST")!=std::string::npos && overview.find("Before 40.00 -> After 40.00")!=std::string::npos);
    check(overview.find("assumed future")!=std::string::npos && overview.find("Boundary 2024-02-28")!=std::string::npos);
    check(overview.find("Base date fixed")!=std::string::npos);
    component->OnEvent(Event::ArrowRight);check(render().find("contribution")!=std::string::npos);
    component->OnEvent(Event::ArrowRight);check(component->OnEvent(Event::End));
    check(render().find("2024-03-29")!=std::string::npos);
    check(component->OnEvent(Event::Home));check(render().find("2024-02-28")!=std::string::npos);
    component->OnEvent(Event::Tab);component->OnEvent(Event::Return);check(back);
    for(int detail=1;detail<=3;++detail) {
        screen.refresh();
        auto pane=screen.component([]{},[]{return Dimensions{80,24};});
        pane->TakeFocus();
        for(int i=0;i<4;++i) pane->OnEvent(Event::Tab);
        for(int i=0;i<detail;++i) pane->OnEvent(Event::ArrowRight);
        auto clickLabel=[&](std::string_view label) {
            auto frame=Screen::Create(Dimension::Fixed(80),Dimension::Fixed(24));
            Render(frame,pane->Render());
            for(int y=0;y<24;++y) for(int x=0;x+static_cast<int>(label.size())<=80;++x) {
                std::size_t i=0;
                while(i<label.size() && frame.CellAt(x+static_cast<int>(i),y).character==label.substr(i,1)) ++i;
                if(i==label.size()) {
                    Mouse mouse;mouse.button=Mouse::Left;mouse.motion=Mouse::Pressed;mouse.x=x;mouse.y=y;
                    return pane->OnEvent(Event::Mouse("",mouse));
                }
            }
            return false;
        };
        check(screen.setTarget(1,9));check(screen.setTarget(2,8));
        check(pane->OnEvent(Event::Character(']')));
        check(pane->OnEvent(Event::Character(']')));
        check(clickLabel("[Undo day]"));checkNear(screen.summary()->after.totalValue,38);
        check(pane->OnEvent(Event::Character('[')));check(pane->OnEvent(Event::Delete));
        checkNear(screen.summary()->after.totalValue,40);
        check(screen.setTarget(1,7));check(clickLabel("[Reset]"));
        checkNear(screen.summary()->after.totalValue,40);
    }
    {
        // Two historical observations followed by 30 future days on 78 cells.
        screen.refresh();
        auto chart=screen.component([]{},[]{return Dimensions{80,24};});
        auto frame=Screen::Create(Dimension::Fixed(80),Dimension::Fixed(24));
        Render(frame,chart->Render());
        int top=0;
        for(int y=0;y<24;++y) {
            std::string line;
            for(int x=0;x<80;++x) line+=frame.CellAt(x,y).character;
            if(line.find("assumed future")!=std::string::npos) top=y+1;
        }
        check(top>0);
        auto mouse=[&](Mouse::Motion motion,int y) {
            Mouse event;event.button=Mouse::Left;event.motion=motion;event.x=28;event.y=y;
            return chart->OnEvent(Event::Mouse("",event));
        };
        auto historicalMouse=[&](Mouse::Motion motion,int y) {
            Mouse e;e.button=Mouse::Left;e.motion=motion;e.x=1;e.y=y;
            return chart->OnEvent(Event::Mouse("",e));
        };
        const double original=screen.curve().front().value;
        check(historicalMouse(Mouse::Pressed,top));check(historicalMouse(Mouse::Moved,top+2));
        check(screen.curve().front().value!=original);
        check(chart->OnEvent(Event::Escape));checkNear(screen.curve().front().value,original);
        check(historicalMouse(Mouse::Pressed,top));check(historicalMouse(Mouse::Moved,top+2));
        check(historicalMouse(Mouse::Released,top+2));check(screen.curve().front().value!=original);
        check(chart->OnEvent(Event::Delete));checkNear(screen.curve().front().value,original);
        check(mouse(Mouse::Pressed,top+2));check(mouse(Mouse::Moved,top+8));
        check(mouse(Mouse::Released,top+8));
        const double dragged=screen.result()->prices()[0].at(10).close;
        check(dragged<10);checkNear(screen.summary()->after.totalValue,2*dragged+20);
        const auto mouseValue=screen.summary()->after.totalValue;
        check(screen.setPreset(ScenarioPreset::Neutral));
        check(screen.setTarget(10,dragged));checkNear(screen.summary()->after.totalValue,mouseValue);
    }
    for(auto size:{Dimensions{64,20},Dimensions{80,24},Dimensions{110,40}}) {
        auto pane=screen.component([]{},[=]{return size;});
        pane->TakeFocus();
        for(int i=0;i<4;++i)pane->OnEvent(Event::Tab);
        for(int i=0;i<3;++i)pane->OnEvent(Event::ArrowRight);
        auto frame=Screen::Create(Dimension::Fixed(size.dimx),Dimension::Fixed(size.dimy));
        Render(frame,pane->Render());const auto contents=frame.ToString();
        check(contents.find("Past assumed MDD")!=std::string::npos);
        check(contents.find("Future MDD")!=std::string::npos);
        check(contents.find("< Prev")!=std::string::npos && contents.find("Next >")!=std::string::npos);
        screen.refresh();
    }
    app.selectScreen(3);auto root=makeAppComponent(app,[]{},[]{return Dimensions{80,20};});root->TakeFocus();
    auto modal=Screen::Create(Dimension::Fixed(80),Dimension::Fixed(20));Render(modal,root->Render());
    check(modal.ToString().find("NOT A FORECAST")!=std::string::npos);
    check(root->OnEvent(Event::Escape) && app.screen()==AppScreen::Dashboard);
    check(app.updatePosition("A",{"A",3,8}));screen.refresh();checkNear(screen.summary()->before.totalValue,50);
    check(app.replaceData(Portfolio{},{}));screen.refresh();check(!screen.result() && !screen.apply());
    auto empty=screen.component([]{},[]{return Dimensions{80,20};});auto emptyCanvas=Screen::Create(Dimension::Fixed(80),Dimension::Fixed(20));Render(emptyCanvas,empty->Render());
    check(emptyCanvas.ToString().find("No valid scenario")!=std::string::npos);
    Portfolio many;std::vector<PriceSeries> manyPrices;
    for(int i=0;i<30;++i) {
        const auto ticker="TICK_"+(i<10 ? std::string("0") : std::string{})+std::to_string(i);
        many.add({ticker,1,1});manyPrices.emplace_back(ticker,std::vector<PricePoint>{{"2024-01-01",10},{"2024-01-02",11}});
    }
    check(app.replaceData(many,manyPrices));screen.refresh();
    auto large=screen.component([]{},[]{return Dimensions{80,20};});large->TakeFocus();
    for(int i=0;i<4;++i) large->OnEvent(Event::Tab);
    large->OnEvent(Event::ArrowRight);check(large->OnEvent(Event::End));
    auto lastContribution=Screen::Create(Dimension::Fixed(80),Dimension::Fixed(20));Render(lastContribution,large->Render());
    check(lastContribution.ToString().find("TICK_29")!=std::string::npos);
    check(large->OnEvent(Event::Home));
    auto firstContribution=Screen::Create(Dimension::Fixed(80),Dimension::Fixed(20));Render(firstContribution,large->Render());
    check(firstContribution.ToString().find("TICK_00")!=std::string::npos);
    std::cout<<"WhatIfScreen: "<<checks<<" checks passed.\n";
}
