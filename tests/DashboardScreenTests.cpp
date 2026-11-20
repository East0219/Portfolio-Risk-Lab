#include "ui/Charts.hpp"
#include "ui/DashboardScreen.hpp"
#include "ui/AppTerminal.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
namespace {
int checks=0;
void check(bool ok) {++checks;if(!ok) throw std::runtime_error("Dashboard check "+std::to_string(checks));}
std::string draw(const risktree::ui::DashboardScreen& dashboard,int width=80,int height=80) {
    auto screen=ftxui::Screen::Create(ftxui::Dimension::Fixed(width),ftxui::Dimension::Fixed(height));
    ftxui::Render(screen,dashboard.render(width));return screen.ToString();
}
}
void runDashboardTests() {
    using namespace risktree;using namespace risktree::ui;using namespace ftxui;
    check(displayNumber(-1234567.8)=="-1,234,567.80");
    check(displayNumber(0.001)=="1.00e-03");
    AppController app;DashboardScreen dashboard(app);
    check(draw(dashboard).find("SYNTHETIC EXAMPLE")!=std::string::npos);
    {
        auto screen=Screen::Create(Dimension::Fixed(100),Dimension::Fixed(80));
        Render(screen,dashboard.render(100,true));
        check(screen.ToString().find("Bond fund")!=std::string::npos);
    }
    const Portfolio p{{{"A",2,8},{"B",1,20}}};
    const std::vector<PriceSeries> prices{
        PriceSeries{"A",{{"2024-01-01",10},{"2024-01-02",12},{"2024-01-03",999}}},
        PriceSeries{"B",{{"2024-01-01",20},{"2024-01-02",22}}}};
    check(app.replaceData(p,prices));
    const auto expected=p.evaluate({{"A",12},{"B",22}});
    const auto& state=app.state();
    check(state.currentValuation.has_value() && state.valueCurve.size()==2);
    check(state.currentValuation->totalValue==expected.totalValue && state.currentValuation->profitLoss==expected.profitLoss);
    check(state.valueCurve.back().close==expected.totalValue && state.historical->endDate=="2024-01-02");
    for(std::size_t i=0;i<2;++i) {
        check(state.currentValuation->positions[i].marketValue==expected.positions[i].marketValue);
        check(state.currentValuation->positions[i].weight==expected.positions[i].weight);
    }
    LineChart trace(4,4);
    trace.curve({{0.1,theme::history},{0.8,theme::history},{1.0,theme::history}});
    auto traceFrame=Screen::Create(Dimension::Fixed(4),Dimension::Fixed(4));
    Render(traceFrame,trace.render());
    for(int x=0;x<4;++x){
        bool painted=false;
        for(int y=0;y<4;++y) painted|=traceFrame.CellAt(x,y).character!=" ";
        check(painted);
    }
    // Canvas ink and empty cells must keep the enclosing panel's colour.
    for(const auto bg:{theme::paper,theme::card}) {
        Render(traceFrame,trace.render()|bgcolor(bg));
        bool hasInk=false;
        for(int y=0;y<4;++y)for(int x=0;x<4;++x) {
            const auto& cell=traceFrame.CellAt(x,y);
            check(cell.background_color==bg);
            hasInk|=cell.foreground_color==theme::history;
        }
        check(hasInk);
    }
    auto ring=Screen::Create(Dimension::Fixed(27),Dimension::Fixed(12));
    Render(ring,allocationRing({0.5,1.0},{theme::history,theme::future},"46.00")|bgcolor(theme::paper));
    // Interior cells are solid. Outside and inside the hole use the panel.
    check(ring.CellAt(2,5).background_color==theme::future);
    check(ring.CellAt(24,5).background_color==theme::history);
    check(ring.CellAt(0,0).background_color==theme::paper);
    check(ring.CellAt(13,4).background_color==theme::paper);
    bool edge=false;
    for(int y=0;y<12;++y)for(int x=0;x<27;++x) {
        const auto& ch=ring.CellAt(x,y).character;
        check(!(ch.size()==3 && ch[0]==char(0xe2) && (static_cast<unsigned char>(ch[1])&0xfc)==0xa0));
        edge|=ch.size()==3;
    }
    check(edge);
    check(ring.ToString().find("46.00")!=std::string::npos);
    const auto text=draw(dashboard);
    for(const auto& label:{"Dashboard","Total value: 46.00","Total cost: 36.00","Total P/L: GAIN +10.00",
        "Return(cost): GAIN +27.78%","Period return: GAIN +15.00%","Historical value","52.17%","47.83%"})
        check(text.find(label)!=std::string::npos);
    check(app.updatePosition("A",{"A",3,8}));
    check(app.state().currentValuation->totalValue==58 && app.state().valueCurve.back().close==58);
    check(draw(dashboard).find("Total value: 58.00")!=std::string::npos);
    check(app.replaceData(Portfolio{{{"A",2,100},{"B",1,100}}},prices));
    auto colored=Screen::Create(Dimension::Fixed(80),Dimension::Fixed(80));Render(colored,dashboard.render(80));
    check(colored.ToString().find("Total P/L: LOSS -254.00")!=std::string::npos);
    bool red=false,green=false;
    for(int y=0;y<80;++y) for(int x=0;x<80;++x) {
        const auto& cell=colored.CellAt(x,y);
        if(cell.character!=" ") {red=red || cell.foreground_color==theme::loss;green=green || cell.foreground_color==theme::gain;}
    }
    check(red && green); // Cost-based loss and period gain are different metrics.
    check(app.replaceData(Portfolio{{{"Z",1,0}}},{PriceSeries{"Z",{{"2024-01-01",50}}}}));
    const auto flat=draw(dashboard);
    check(flat.find("Return(cost): N/A")!=std::string::npos && flat.find("Period return: FLAT 0.00%")!=std::string::npos);
    check(flat.find("Scale: 50.00 .. 50.00")!=std::string::npos);
    check(!app.replaceData(Portfolio{{{"MISSING",1,1}}},{}));
    check(app.state().currentValuation->totalValue==50);
    check(app.replaceData(Portfolio{},{}));
    check(!app.state().currentValuation && app.state().valueCurve.empty());
    check(draw(dashboard).find("No holdings")!=std::string::npos);
    Portfolio many;std::vector<PriceSeries> manyPrices;
    for(int i=0;i<30;++i) {
        const auto ticker="DASH_"+(i<10?std::string("0"):std::string{})+std::to_string(i);
        many.add({ticker,1,1});manyPrices.emplace_back(ticker,std::vector<PricePoint>{{"2024-01-01",10},{"2024-01-02",11}});
    }
    check(app.replaceData(many,manyPrices));check(!app.loadData("missing.csv","missing.csv"));app.selectScreen(0);
    Dimensions size{80,20};auto root=makeAppComponent(app,[]{},[&]{return size;});root->TakeFocus();
    const auto render=[&] {auto screen=Screen::Create(Dimension::Fixed(size.dimx),Dimension::Fixed(size.dimy));Render(screen,root->Render());return screen.ToString();};
    std::string pages=render();
    for(int i=0;i<80;++i) {check(root->OnEvent(Event::PageDown));pages+=render();}
    for(int i=0;i<30;++i) check(pages.find("DASH_"+(i<10?std::string("0"):std::string{})+std::to_string(i))!=std::string::npos);
    check(pages.find("Historical value")!=std::string::npos && pages.find("Total value: 330.00")!=std::string::npos);
    root->OnEvent(Event::End);check(render().find("Error:")!=std::string::npos);
    root->OnEvent(Event::Home);check(render().find("Dashboard")!=std::string::npos);
    size={100,30};check(render().find("Total value: 330.00")!=std::string::npos);
    size={64,20};root->OnEvent(Event::Home);check(render().find("Total value: 330.00")!=std::string::npos);
    size={50,10};check(render().find("terminal too small")!=std::string::npos);
    std::cout<<"DashboardScreen: "<<checks<<" checks passed.\n";
}
