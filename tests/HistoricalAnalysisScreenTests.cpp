#include "ui/HistoricalAnalysisScreen.hpp"
#include "ui/AppTerminal.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
namespace {
int checks=0;
void check(bool ok) {++checks;if(!ok) throw std::runtime_error("Historical screen check "+std::to_string(checks));}
}
void runHistoricalScreenTests() {
    using namespace risktree;using namespace risktree::ui;using namespace ftxui;
    AppController app;
    const Portfolio portfolio{{{"A",1,80}}};
    const std::vector<PriceSeries> prices{PriceSeries{"A",{{"2024-01-01",100},{"2024-01-02",50},
        {"2024-01-04",120},{"2024-01-05",90}}}};
    check(app.replaceData(portfolio,prices));
    HistoricalAnalysisScreen history(app);
    RiskAnalyzer reference(portfolio,prices);
    check(history.analysis().has_value());
    check(history.analysis()->risk.maxDrawdown==0.5);
    check(history.analysis()->drawdownPeakDate=="2024-01-01" && history.analysis()->drawdownTroughDate=="2024-01-02");
    const auto points=history.plot(80,20);
    check(points.size()==4 && points[0].peak && points[1].trough);
    check(points[0].drawdown && points[1].drawdown && !points[2].drawdown);
    check(points[0].x==0 && points.back().x==79 && points[2].y==0 && points[1].y==19);
    check(history.setDates("2024-01-03","2024-01-05"));
    const auto subset=*reference.analyzeDates("2024-01-03","2024-01-05");
    check(history.analysis()->startDate==subset.startDate && history.analysis()->returnRate==subset.returnRate);
    check(history.analysis()->risk.maxDrawdown==subset.risk.maxDrawdown);
    check(RiskAnalyzer::contributions(portfolio,prices,subset).front().profitLoss==-30);
    check(history.plot(1,1).size()==2 && history.plot(1,1)[0].x==0);
    check(history.setDates("2024-01-02","2024-01-02"));
    check(history.analysis()->risk.maxDrawdown==0 && history.analysis()->returnRate==0);
    const auto single=history.plot(11,9);check(single.size()==1 && single[0].x==5 && single[0].y==4);
    check(!single[0].peak && !single[0].trough && !single[0].drawdown);
    check(!history.setDates("2024-01-03","2024-01-03"));
    check(!history.analysis() && history.plot(80,20).empty());
    check(history.feedback().find("No observations")!=std::string::npos);
    for(const auto& dates:std::vector<std::pair<std::string,std::string>>{
        {"2024-01-05","2024-01-01"},{"bad","2024-01-05"},{"2024-02-30","2024-03-01"},{"",""}}) {
        check(!history.setDates(dates.first,dates.second));check(!history.analysis());
        check(history.feedback().find("Error:")!=std::string::npos);
    }
    check(history.setDates("2020-01-01","2030-01-01"));
    check(history.analysis()->begin==0 && history.analysis()->end==4);
    bool back=false;auto component=history.component([&]{back=true;},[]{return Dimensions{80,20};});
    component->TakeFocus();check(history.typing());
    const auto submitted=*history.analysis();
    check(component->OnEvent(Event::Return));
    check(history.analysis().has_value());
    check(history.analysis()->startDate==submitted.startDate && history.analysis()->endDate==submitted.endDate);
    check(history.analysis()->returnRate==submitted.returnRate && history.analysis()->risk.maxDrawdown==submitted.risk.maxDrawdown);
    // The first input is selected; appending a letter must immediately clear analysis.
    component->OnEvent(Event::End);component->OnEvent(Event::Character('x'));
    check(!history.analysis());
    component->OnEvent(Event::Backspace);check(history.analysis().has_value());
    component->OnEvent(Event::Tab);check(history.typing());
    check(component->OnEvent(Event::Return));
    check(history.analysis().has_value());
    check(history.analysis()->begin==submitted.begin && history.analysis()->end==submitted.end);
    // An invalid submission stays invalid, and one Backspace repairs the field:
    // Enter must not have appended a hidden newline to either date input.
    component->OnEvent(Event::End);component->OnEvent(Event::Character('x'));
    check(!history.analysis());
    check(component->OnEvent(Event::Return));
    check(!history.analysis() && history.feedback().find("Error:")!=std::string::npos);
    component->OnEvent(Event::Backspace);check(history.analysis().has_value());
    check(component->OnEvent(Event::Return));check(history.analysis().has_value());
    component->OnEvent(Event::Tab);check(!history.typing());
    auto screen=Screen::Create(Dimension::Fixed(80),Dimension::Fixed(20));Render(screen,component->Render());
    const auto rendered=screen.ToString();
    check(rendered.find("MDD 50.00%")!=std::string::npos && rendered.find("2024-01-02")!=std::string::npos);
    check(rendered.find("Red: MDD path")!=std::string::npos && rendered.find("Esc/Back return")!=std::string::npos);
    component->OnEvent(Event::Tab);component->OnEvent(Event::Return);check(history.analysis()->begin==0);
    component->OnEvent(Event::Tab);component->OnEvent(Event::Return);
    auto contributions=Screen::Create(Dimension::Fixed(80),Dimension::Fixed(20));
    Render(contributions,component->Render());
    check(contributions.ToString().find("A   -10.00")!=std::string::npos);
    component->OnEvent(Event::Tab);component->OnEvent(Event::Return);check(back);
    app.selectScreen(2);Dimensions size{80,20};auto root=makeAppComponent(app,[]{},[&]{return size;});root->TakeFocus();
    auto modal=Screen::Create(Dimension::Fixed(80),Dimension::Fixed(20));Render(modal,root->Render());
    check(modal.ToString().find("Chart scale:")!=std::string::npos);
    size={100,30};auto larger=Screen::Create(Dimension::Fixed(100),Dimension::Fixed(30));Render(larger,root->Render());
    check(larger.ToString().find("MDD 50.00%")!=std::string::npos);
    check(root->OnEvent(Event::Escape));check(app.screen()==AppScreen::Dashboard);
    check(app.replaceData(Portfolio{},{}));history.refresh();check(!history.analysis());
    check(!history.apply() && history.feedback().find("No common")!=std::string::npos);
    check(app.replaceData(portfolio,{PriceSeries{"A",{{"2024-01-01",50},{"2024-01-02",100},{"2024-01-03",80}}}}));
    history.refresh();check(std::abs(history.analysis()->risk.maxDrawdown-0.2)<1e-12);
    check(history.analysis()->drawdownPeakDate=="2024-01-02" && history.analysis()->drawdownTroughDate=="2024-01-03");
    check(app.replaceData(portfolio,{PriceSeries{"A",{{"2024-01-01",50},{"2024-01-02",50}}}}));
    history.refresh();check(history.analysis()->risk.maxDrawdown==0);
    for(const auto& p:history.plot(10,10)) check(!p.drawdown && p.y==5);
    std::cout<<"HistoricalAnalysisScreen: "<<checks<<" checks passed.\n";
}
