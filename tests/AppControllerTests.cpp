#include "AppController.hpp"
#include "ui/AppTerminal.hpp"
#include <iostream>
#include <fstream>
#include <chrono>
#include <stdexcept>
namespace {
int checks=0;
void check(bool ok) {++checks;if(!ok) throw std::runtime_error("AppController assertion failed at check " + std::to_string(checks));}
}
void runAppControllerTests() {
    using namespace risktree;using namespace ftxui;
    AppController app;
    check(app.state().exampleData && app.state().historical.has_value());
    check(app.state().scenarios.size()==3 && app.state().comparison->rows.size()==3);
    const double value=app.state().historical->endValue;
    for(int i=0;i<6;++i) {check(app.selectScreen(i));check(!app.view().title.empty() && !app.view().lines.empty());}
    check(!app.selectScreen(6) && app.screen()==AppScreen::Help);
    check(!app.selectScreen(-1));
    check(!app.loadData("does-not-exist.csv","also-missing.csv"));
    check(app.view().feedback.find("Error:")!=std::string::npos);
    check(app.state().historical->endValue==value);
    check(!app.replaceData(Portfolio{{{"MISSING",1,1}}},{}));
    check(app.state().historical->endValue==value);
    const auto dataRoot=std::filesystem::exists("data/sample_prices.csv")
        ? std::filesystem::path{"data"} : std::filesystem::path{"../data"};
    check(app.loadData(dataRoot/"sample_portfolio.csv",dataRoot/"sample_prices.csv"));
    check(!app.state().exampleData && app.state().historical->endValue==2905);
    // A failed reload must preserve the published analysis, not just the holdings.
    const auto fixture=std::filesystem::temp_directory_path()/
        ("risktree-reload-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!std::filesystem::create_directory(fixture))
        throw std::runtime_error("Could not create CSV reload fixture");
    struct Cleanup {
        std::filesystem::path directory;
        ~Cleanup() {std::error_code error;std::filesystem::remove_all(directory,error);}
    } cleanup{fixture};
    const auto demoHoldings=fixture/"demo-holdings.csv", demoPrices=fixture/"demo-prices.csv";
    AppController demoApp;
    check(demoApp.saveData(demoHoldings,demoPrices));
    check(demoApp.loadData(demoHoldings,demoPrices) && demoApp.state().exampleData);
    check(demoApp.state().historical->endValue==value);
    const auto holdings=fixture/"holdings.csv", prices=fixture/"prices.csv";
    check(app.saveData(holdings,prices));
    AppController restored;
    check(restored.loadData(holdings,prices));
    check(restored.state().valueCurve.size()==app.state().valueCurve.size());
    const auto revision=restored.state().revision;
    const auto& original=app.state();
    {
        std::ofstream invalid(prices,std::ios::app);
        invalid<<"BROKEN,2026-01-01,0\n";
        invalid.close();
        check(bool(invalid));
    }
    check(!restored.loadData(holdings,prices));
    const auto& retained=restored.state();
    check(retained.revision==revision && !retained.exampleData);
    check(retained.portfolio.size()==original.portfolio.size());
    check(retained.historical && retained.historical->endValue==original.historical->endValue);
    check(retained.valueCurve.size()==original.valueCurve.size());
    for(std::size_t day=0;day<original.valueCurve.size();++day) {
        check(retained.valueCurve[day].date==original.valueCurve[day].date);
        check(retained.valueCurve[day].close==original.valueCurve[day].close);
    }
    check(retained.comparison && retained.comparison->rows.size()==original.comparison->rows.size());
    for(std::size_t i=0;i<original.comparison->rows.size();++i) {
        const auto& actual=retained.comparison->rows[i];
        const auto& expected=original.comparison->rows[i];
        check(actual.name==expected.name);
        check(actual.summary.after.totalValue==expected.summary.after.totalValue);
        check(actual.summary.risk.maxDrawdown==expected.summary.risk.maxDrawdown);
    }
    check(app.replaceData(Portfolio{},{}));check(!app.state().historical && app.state().scenarios.empty());
    for(int i=0;i<6;++i) {app.selectScreen(i);check(!app.view().lines.empty());}
    check(app.resetDemo() && app.state().historical->endValue==value);
    app.selectScreen(0);bool exited=false;
    auto component=ui::makeAppComponent(app,[&]{exited=true;});component->TakeFocus();
    for(char key='1';key<='6';++key) {
        check(component->OnEvent(Event::Character(key)));
        check(static_cast<int>(app.screen())==key-'1');
    }
    check(component->OnEvent(Event::Escape) && app.screen()==AppScreen::Dashboard);
    check(component->OnEvent(Event::ArrowRight) && app.screen()==AppScreen::Portfolio);
    check(!component->OnEvent(Event::Character('7')));
    check(component->OnEvent(Event::Character('h')) && app.screen()==AppScreen::Help);
    check(component->OnEvent(Event::Character('?')));
    // Navigation stays active on settings; ticker inputs consume literal shortcuts.
    check(component->OnEvent(Event::Character('2')));
    component->OnEvent(Event::Tab);
    component->OnEvent(Event::Tab);
    const auto before=app.screen();component->OnEvent(Event::Character('3'));
    component->OnEvent(Event::Character('q'));check(app.screen()==before && !exited);
    component->OnEvent(Event::Escape);
    check(component->OnEvent(Event::Character('q')) && exited);
    exited=false;check(component->OnEvent(Event::CtrlC) && exited);
    for(const char screenKey:{'2','3','4'}) {
        AppController submitted;
        auto terminal=ui::makeAppComponent(submitted,[]{});
        terminal->TakeFocus();
        check(terminal->OnEvent(Event::Character(screenKey)));
        check(terminal->OnEvent(Event::Tab));
        if(screenKey=='2')check(terminal->OnEvent(Event::Tab));
        if(screenKey=='4')check(terminal->OnEvent(Event::TabReverse));
        check(terminal->OnEvent(Event::Return));
        check(terminal->OnEvent(Event::Character('5')));
        check(submitted.screen()==AppScreen::Comparison);
    }
    // Activate the actual Back button, then navigate and quit without a focus-changing click.
    for(const char key : {'2','3','4'}) {
        app.selectScreen(0);
        bool quit=false;
        auto root=ui::makeAppComponent(app,[&]{quit=true;});
        root->TakeFocus();
        check(root->OnEvent(Event::Character(key)));
        check(root->OnEvent(Event::Tab)); // Move from the navigation menu to the first pane control.
        check(root->OnEvent(Event::TabReverse));
        if(key=='4') check(root->OnEvent(Event::TabReverse)); // Exact-price field follows Back.
        check(root->OnEvent(Event::Return));
        check(app.screen()==AppScreen::Dashboard);
        check(root->OnEvent(Event::Character('4')));
        check(app.screen()==AppScreen::WhatIf);
        check(root->OnEvent(Event::Character('q')) && quit);
    }
    for(int i=0;i<6;++i) {
        app.selectScreen(i);
        auto canvas=Screen::Create(Dimension::Fixed(100),Dimension::Fixed(30));
        Render(canvas,ui::renderAppView(app,100,30));
        check(canvas.ToString().find(app.view().title)!=std::string::npos);
    }
    auto smallCanvas=Screen::Create(Dimension::Fixed(50),Dimension::Fixed(10));
    Render(smallCanvas,ui::renderAppView(app,50,10));
    check(smallCanvas.ToString().find("terminal too small")!=std::string::npos);
    Portfolio manyHoldings;
    std::vector<PriceSeries> manyPrices;
    for(int i=0;i<30;++i) {
        const std::string ticker="HOLDING_"+(i<10 ? std::string("0") : std::string{})+std::to_string(i);
        manyHoldings.add({ticker,1,1});
        manyPrices.emplace_back(ticker,std::vector<PricePoint>{{"2024-01-01",10},{"2024-01-02",11}});
    }
    check(app.replaceData(manyHoldings,manyPrices));
    check(!app.loadData("missing.csv","missing.csv"));
    app.selectScreen(0);
    Dimensions testSize{80,20};
    auto scrollable=ui::makeAppComponent(app,[]{},[&]{return testSize;});
    scrollable->TakeFocus();
    const auto draw=[&] {
        auto canvas=Screen::Create(Dimension::Fixed(testSize.dimx),Dimension::Fixed(testSize.dimy));
        Render(canvas,scrollable->Render());return canvas.ToString();
    };
    const auto top=draw();
    check(top.find("Dashboard")!=std::string::npos && top.find("HOLDING_29")==std::string::npos);
    std::string visited=top;
    for(int i=0;i<40;++i) {
        check(scrollable->OnEvent(Event::PageDown));visited+=draw();
        check(app.screen()==AppScreen::Dashboard);
    }
    for(int i=0;i<30;++i) {
        const auto ticker="HOLDING_"+(i<10 ? std::string("0") : std::string{})+std::to_string(i);
        check(visited.find(ticker)!=std::string::npos);
    }
    check(scrollable->OnEvent(Event::End));
    check(draw().find("Error:")!=std::string::npos);
    check(draw().find("reading")!=std::string::npos);
    check(scrollable->OnEvent(Event::PageUp));
    check(draw()!=top);
    check(scrollable->OnEvent(Event::Home));check(draw()==top);
    // End scrolls the dashboard even with its footer button focused.
    scrollable->OnEvent(Event::Tab);scrollable->OnEvent(Event::End);
    check(draw().find("Error:")!=std::string::npos);
    scrollable->OnEvent(Event::Escape);scrollable->OnEvent(Event::Character('1'));
    check(draw().find("Dashboard")!=std::string::npos);
    scrollable->OnEvent(Event::End);(void)draw();
    testSize={100,30};check(draw().find("Error:")!=std::string::npos);
    scrollable->OnEvent(Event::Home);check(draw().find("Dashboard")!=std::string::npos);
    char name[]="risktree", help[]="--help", demo[]="--demo", unknown[]="--unknown";
    char* args[]={name,help};check(app.run(2,args)==0);
    args[1]=demo;check(app.run(2,args)==0);
    args[1]=unknown;check(app.run(2,args)==1);
    char benchmark[]="--benchmark";args[1]=benchmark;check(app.run(2,args)==1);
    char output[]="unused.csv";char* legacy[]={name,benchmark,output};check(app.run(3,legacy)==1);
    std::cout<<"AppController: "<<checks<<" checks passed (including FTXUI events/rendering).\n";
}
