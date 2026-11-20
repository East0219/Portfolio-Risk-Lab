#include "ui/AppTerminal.hpp"
#include "ui/ScenarioComparisonScreen.hpp"
#include <iostream>
#include <stdexcept>

void runComparisonScreenTests() {
    using namespace risktree;
    using namespace risktree::ui;
    using namespace ftxui;
    int checks=0;
    auto check=[&](bool ok){++checks;if(!ok) throw std::runtime_error("Comparison screen check "+std::to_string(checks));};
    AppController app;
    Portfolio p{{{"A",2,40}}};
    check(app.replaceData(p,{PriceSeries{"A",{{"2024-01-01",50},{"2024-01-02",60}}}}));
    Dimensions dimensions{80,20};
    auto root=makeAppComponent(app,[]{},[&]{return dimensions;});
    root->TakeFocus();
    auto draw=[&] {
        auto screen=Screen::Create(Dimension::Fixed(dimensions.dimx),Dimension::Fixed(dimensions.dimy));
        Render(screen,root->Render());return screen;
    };
    auto click=[&](std::string_view label,int fromRow=0) {
        auto frame=draw();
        for(int y=fromRow;y<dimensions.dimy;++y) for(int x=0;x+static_cast<int>(label.size())<=dimensions.dimx;++x) {
            std::size_t i=0;
            while(i<label.size() && frame.CellAt(x+static_cast<int>(i),y).character==label.substr(i,1)) ++i;
            if(i!=label.size()) continue;
            Mouse m;m.x=x;m.y=y;m.button=Mouse::Left;m.motion=Mouse::Pressed;
            root->OnEvent(Event::Mouse("",m));m.motion=Mouse::Released;root->OnEvent(Event::Mouse("",m));
            return true;
        }
        return false;
    };
    check(click("5 Compare"));check(app.screen()==AppScreen::Comparison);
    auto latest=draw().ToString();
    check(latest.find("132.00")!=std::string::npos && latest.find("2024-01-02")!=std::string::npos);
    check(click("<",1));
    auto earlier=draw().ToString();
    check(earlier.find("2024-01-01")!=std::string::npos && earlier.find("110.00")!=std::string::npos);
    check(app.state().comparison->dates.front()=="2024-01-02");
    check(click("Optimistic",12));check(draw().ToString().find("A    10.00")!=std::string::npos);
    dimensions={110,40};
    check(click(">",1));check(draw().ToString().find("A    12.00")!=std::string::npos);
    check(root->OnEvent(Event::Character('4')));
    check(click("Custom"));
    check(root->OnEvent(Event::Character('5')));
    check(draw().ToString().find("Custom")!=std::string::npos);
    check(click("<",1));check(draw().ToString().find("Custom")==std::string::npos);
    check(click(">",1));check(draw().ToString().find("Custom")!=std::string::npos);
    check(root->OnEvent(Event::Character('4')));check(click("[Reset]"));
    check(root->OnEvent(Event::Character('5')));check(draw().ToString().find("Custom")==std::string::npos);
    check(root->OnEvent(Event::Character('1')));
    check(app.replaceData(Portfolio{},{}));check(root->OnEvent(Event::Character('5')));
    check(draw().ToString().find("No common")!=std::string::npos);
    std::cout<<"ScenarioComparisonScreen: "<<checks<<" checks passed.\n";
}
