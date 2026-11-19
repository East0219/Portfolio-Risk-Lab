#include "Language.hpp"
#include "ui/AppTerminal.hpp"
#include <iostream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

void runLanguageTests() {
    using namespace risktree;
    using namespace ftxui;
    int checks=0;
    auto check=[&](bool ok){if(!ok) throw std::runtime_error("Language test "+std::to_string(checks+1));++checks;};
    check(language()==Language::Korean);
    AppController app;
    const auto value=app.state().currentValuation->totalValue;
    Dimensions size{64,20};
    auto root=ui::makeAppComponent(app,[]{},[&]{return size;});root->TakeFocus();
    auto frame=[&] {
        auto screen=Screen::Create(Dimension::Fixed(size.dimx),Dimension::Fixed(size.dimy));
        Render(screen,root->Render());return screen;
    };
    auto go=[&](char key){check(root->OnEvent(Event::Character(key)));return frame().ToString();};
    const char* ko[]={"대시보드","보유 내역 편집","과거 분석","가정 시뮬레이터","시나리오 비교","한국어 / English"};
    const char* en[]={"Dashboard","Portfolio editor","Historical Analysis","What-if Simulator","Scenario Comparison","한국어 / English"};
    for(int i=0;i<6;++i) check(go(static_cast<char>('1'+i)).find(ko[i])!=std::string::npos);
    const auto revision=app.state().revision;
    go('4');
    check(root->OnEvent(Event::Tab));check(root->OnEvent(Event::ArrowRight));
    const auto target=app.state().comparison->rows.back().summary.after.totalValue;
    std::ostringstream expected;expected<<std::fixed<<std::setprecision(2)<<target;
    check(frame().ToString().find(expected.str())!=std::string::npos);
    go('6');
    check(localizedStatus("Error: x.csv:3: Wrong column count")=="오류: x.csv:3: CSV 열 개수가 잘못되었습니다");
    check(localizedStatus("Missing price for Neutral")=="가격 누락: Neutral");
    check(root->OnEvent(Event::Character('l')) && language()==Language::English);
    size={80,20};
    for(int i=0;i<6;++i) check(go(static_cast<char>('1'+i)).find(en[i])!=std::string::npos);
    auto screen=frame();
    bool clicked=false;
    for(int y=1;y<size.dimy && !clicked;++y) for(int x=0;x<size.dimx && !clicked;++x) {
        if(screen.CellAt(x,y).character!="한") continue;
        Mouse mouse;mouse.x=x;mouse.y=y;mouse.button=Mouse::Left;mouse.motion=Mouse::Pressed;
        root->OnEvent(Event::Mouse("",mouse));mouse.motion=Mouse::Released;root->OnEvent(Event::Mouse("",mouse));
        clicked=true;
    }
    check(app.state().revision==revision);
    check(clicked && language()==Language::Korean);
    check(go('4').find("비관")!=std::string::npos);
    check(frame().ToString().find(expected.str())!=std::string::npos);
    check(app.state().currentValuation->totalValue==value);
    std::cout<<"Language: "<<checks<<" checks passed.\n";
}
