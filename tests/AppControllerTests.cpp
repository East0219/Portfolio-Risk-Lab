#include "AppController.hpp"
#include "ui/AppTerminal.hpp"
#include <iostream>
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
    for(int i=0;i<7;++i) {check(app.selectScreen(i));check(!app.view().title.empty() && !app.view().lines.empty());}
    check(!app.selectScreen(7) && app.screen()==AppScreen::Help);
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
    check(app.replaceData(Portfolio{},{}));check(!app.state().historical && app.state().scenarios.empty());
    for(int i=0;i<7;++i) {app.selectScreen(i);check(!app.view().lines.empty());}
    check(app.resetDemo() && app.state().historical->endValue==value);
    app.selectScreen(0);bool exited=false;
    auto component=ui::makeAppComponent(app,[&]{exited=true;});component->TakeFocus();
    for(char key='1';key<='7';++key) {
        check(component->OnEvent(Event::Character(key)));
        check(static_cast<int>(app.screen())==key-'1');
    }
    check(component->OnEvent(Event::Escape) && app.screen()==AppScreen::Dashboard);
    check(component->OnEvent(Event::ArrowDown) && app.screen()==AppScreen::Portfolio);
    check(component->OnEvent(Event::Character('h')) && app.screen()==AppScreen::Help);
    check(component->OnEvent(Event::Character('?')));
    // A Tab moves focus to the path input; shortcuts must become literal input.
    component->OnEvent(Event::Tab);
    const auto before=app.screen();component->OnEvent(Event::Character('3'));
    component->OnEvent(Event::Character('q'));check(app.screen()==before && !exited);
    component->OnEvent(Event::Escape);
    check(component->OnEvent(Event::Character('q')) && exited);
    exited=false;check(component->OnEvent(Event::CtrlC) && exited);
    for(int i=0;i<7;++i) {
        app.selectScreen(i);
        auto canvas=Screen::Create(Dimension::Fixed(100),Dimension::Fixed(30));
        Render(canvas,ui::renderAppView(app,100,30));
        check(canvas.ToString().find(app.view().title)!=std::string::npos);
    }
    auto smallCanvas=Screen::Create(Dimension::Fixed(50),Dimension::Fixed(10));
    Render(smallCanvas,ui::renderAppView(app,50,10));
    check(smallCanvas.ToString().find("terminal too small")!=std::string::npos);
    char name[]="risktree", help[]="--help", demo[]="--demo", unknown[]="--unknown";
    char* args[]={name,help};check(app.run(2,args)==0);
    args[1]=demo;check(app.run(2,args)==0);
    args[1]=unknown;check(app.run(2,args)==1);
    std::cout<<"AppController: "<<checks<<" checks passed (including FTXUI events/rendering).\n";
}
