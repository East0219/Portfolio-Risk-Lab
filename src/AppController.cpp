#include "AppController.hpp"
#include "CsvStorage.hpp"
#include "ui/AppTerminal.hpp"
#include <iomanip>
#include <cstdio>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string_view>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif
namespace risktree {
namespace {
std::string number(double value) { std::ostringstream s;s<<std::fixed<<std::setprecision(2)<<value;return s.str(); }
}
AppController::AppController() { if(!resetDemo()) throw std::runtime_error(feedback_); }
const AppState& AppController::state() const noexcept { return state_; }
AppScreen AppController::screen() const noexcept { return screen_; }
bool AppController::selectScreen(int index) {
    if(index<0 || index>6) { feedback_="Invalid screen index";return false; }
    screen_=static_cast<AppScreen>(index);return true;
}
bool AppController::replaceData(Portfolio portfolio,std::vector<PriceSeries> history,bool example) {
    try {
        AppState next;next.portfolio=std::move(portfolio);next.history=std::move(history);next.exampleData=example;
        RiskAnalyzer analyzer(next.portfolio,next.history);
        if(!next.portfolio.empty() && analyzer.empty()) throw std::invalid_argument("No common historical dates for holdings");
        next.historical=analyzer.analyze(0,analyzer.size());
        if(next.historical) {
            ScenarioEngine engine(next.portfolio,next.history);
            next.scenarios.push_back({"Optimistic",engine.generate(ScenarioPreset::Optimistic)});
            next.scenarios.push_back({"Neutral",engine.generate(ScenarioPreset::Neutral)});
            next.scenarios.push_back({"Pessimistic",engine.generate(ScenarioPreset::Pessimistic)});
            next.comparison=ScenarioComparator::compare(next.scenarios);
        }
        state_=std::move(next);feedback_=example ? "Loaded synthetic example data" : "CSV data loaded";return true;
    } catch(const std::exception& error) { feedback_="Error: "+std::string(error.what());return false; }
}
bool AppController::loadData(const std::filesystem::path& holdings,const std::filesystem::path& prices) {
    try { return replaceData(CsvStorage::loadPortfolio(holdings),CsvStorage::loadPrices(prices),false); }
    catch(const std::exception& error) { feedback_="Error: "+std::string(error.what());return false; }
}
bool AppController::addPosition(Position position) {
    try { auto next=state_.portfolio;next.add(std::move(position));
        if(!replaceData(std::move(next),state_.history,state_.exampleData)) return false;
        feedback_="Position added";return true;
    } catch(const std::exception& e) { feedback_="Error: "+std::string(e.what());return false; }
}
bool AppController::updatePosition(std::string_view ticker,Position replacement) {
    try { auto next=state_.portfolio;next.update(ticker,std::move(replacement));
        if(!replaceData(std::move(next),state_.history,state_.exampleData)) return false;
        feedback_="Position changed";return true;
    } catch(const std::exception& e) { feedback_="Error: "+std::string(e.what());return false; }
}
bool AppController::removePosition(std::string_view ticker) {
    try { auto next=state_.portfolio;next.remove(ticker);
        if(!replaceData(std::move(next),state_.history,state_.exampleData)) return false;
        feedback_="Position deleted";return true;
    } catch(const std::exception& e) { feedback_="Error: "+std::string(e.what());return false; }
}
bool AppController::saveData(const std::filesystem::path& holdings,const std::filesystem::path& prices) {
    try {
        if(holdings.empty() || prices.empty()) throw std::invalid_argument("CSV paths must not be empty");
        // Resolve existing ancestors even when the destination files do not
        // exist yet (e.g. real/new.csv and symlink-to-real/new.csv).
        const auto holdingsDestination=std::filesystem::weakly_canonical(std::filesystem::absolute(holdings));
        const auto pricesDestination=std::filesystem::weakly_canonical(std::filesystem::absolute(prices));
        if(holdingsDestination==pricesDestination ||
           (std::filesystem::exists(holdings) && std::filesystem::exists(prices) && std::filesystem::equivalent(holdings,prices)))
            throw std::invalid_argument("Holdings and prices must use different files");
        CsvStorage::savePortfolio(holdings,state_.portfolio);CsvStorage::savePrices(prices,state_.history);
        feedback_="Saved both CSV files";return true;
    } catch(const std::exception& e) { feedback_="Error saving CSV (files may be partially written): "+std::string(e.what());return false; }
}
bool AppController::resetDemo() {
    Portfolio p{{{"DEMO_A",10,90},{"DEMO_B",5,180},{"DEMO_C",20,45}}};
    return replaceData(std::move(p),{
        PriceSeries::synthetic("DEMO_A","2026-01-01",60,100,42),
        PriceSeries::synthetic("DEMO_B","2026-01-01",60,200,43),
        PriceSeries::synthetic("DEMO_C","2026-01-01",60,50,44)},true);
}
AppView AppController::view() const {
    static const char* titles[]={"Dashboard","Portfolio","Historical Analysis","What-if Simulator","Scenario Comparison","Data Structure Benchmark","Help / Exit"};
    AppView v{titles[static_cast<int>(screen_)],{},feedback_};
    v.lines.push_back(state_.exampleData ? "SYNTHETIC EXAMPLE DATA - not real market prices" : "User CSV data - supplied offline");
    if(screen_==AppScreen::Help) {
        v.lines.insert(v.lines.end(),{"1-7: switch screens when not typing | arrows: menu | Tab: focus", "h / ?: help | Esc: Dashboard | q / Ctrl-C: exit",
            "PageUp/PageDown: scroll content | Home/End: first/last content (outside CSV inputs)",
            "CSV fields accept paths. Load validates both files before replacing state.",
            "Demo restores synthetic data. Resize redraws automatically; small terminals show a notice.",
            "What-if assumptions only, not forecasts. Fixed holdings; no fees/taxes/dividends.",
            "Portfolio: e opens editor; select holding, edit fields, action, then confirm.",
            "Historical Analysis: e opens date inputs and the MDD chart.",
            "More detailed screen controls/charts remain in other UI issues."});return v;
    }
    if(screen_==AppScreen::Benchmark) {
        v.lines.push_back("Run: risktree --benchmark [output.csv]");
        v.lines.push_back("Headless benchmark is available. Interactive benchmark controls belong to issue #17.");return v;
    }
    if(!state_.historical) { v.lines.push_back("No holdings / no analysis available");return v; }
    const auto& h=*state_.historical;
    if(screen_==AppScreen::Dashboard || screen_==AppScreen::Historical) {
        v.lines.push_back(h.startDate+" -> "+h.endDate);
        v.lines.push_back("Portfolio value: "+number(h.endValue)+" | Period return: "+number(h.returnRate*100)+"%");
        v.lines.push_back("MDD: "+number(h.risk.maxDrawdown*100)+"% | "+h.drawdownPeakDate+" -> "+h.drawdownTroughDate);
        if(screen_==AppScreen::Historical) {
            v.lines.push_back("Press e to select dates and view the MDD chart");
            v.lines.push_back(h.drawdownDescription);
        }
    }
    if(screen_==AppScreen::Portfolio) {
        v.lines.push_back("Press e to edit holdings and save/load CSV files");
        for(const auto& p:state_.portfolio.positions()) v.lines.push_back(p.ticker+" | quantity "+number(p.quantity)+" | average cost "+number(p.averageCost));
    }
    if(screen_==AppScreen::WhatIf || screen_==AppScreen::Comparison)
        for(const auto& row:state_.comparison->rows) v.lines.push_back(row.name+" | final "+number(row.summary.after.totalValue)+
            " | change "+number(row.summary.returnRate*100)+"% | MDD "+number(row.summary.risk.maxDrawdown*100)+"%");
    v.lines.push_back("More detailed screen controls/charts remain in other UI issues.");return v;
}
int AppController::run(int argc,char* argv[]) {
    try {
        if(argc==2 && std::string_view(argv[1])=="--help") {
            std::cout<<"RiskTree | Usage: risktree [--help|--demo|--benchmark [output.csv]]\n"
                <<"No arguments: FTXUI terminal. Demo: synthetic offline analysis, no terminal needed.\n";return 0;
        }
        if(argc==2 && std::string_view(argv[1])=="--demo") {
            if(!resetDemo()) throw std::runtime_error(feedback_);
            selectScreen(0);for(const auto& line:view().lines) std::cout<<line<<'\n';
            selectScreen(4);for(const auto& line:view().lines) std::cout<<line<<'\n';return 0;
        }
        if((argc==2 || argc==3) && std::string_view(argv[1])=="--benchmark") {
            const std::filesystem::path path=argc==3 ? argv[2] : "results/benchmark.csv";
            if(path.empty()) throw std::invalid_argument("Empty benchmark output path");
            if(path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
            const auto report=BenchmarkRunner::run({},&std::cout);BenchmarkRunner::saveCsv(path,report);
            for(const auto& row:report.measurements) {
                std::cout<<row.size<<' '<<row.operation<<'/'<<row.workload<<" linear_ns="<<row.linearMedianNs<<" tree_ns="<<row.treeMedianNs;
                if(row.speedup) std::cout<<" speedup="<<*row.speedup;
                if(row.operation=="query") { std::cout<<" break_even_queries=";if(row.breakEvenQueries) std::cout<<*row.breakEvenQueries;else std::cout<<"none"; }
                std::cout<<'\n';
            }
            std::cout<<"Measured results saved to "<<path.string()<<'\n';return 0;
        }
        if(argc!=1) { std::cerr<<"Invalid arguments. Use --help.\n";return 1; }
#ifdef _WIN32
        const bool terminal=_isatty(_fileno(stdin)) && _isatty(_fileno(stdout));
#else
        const bool terminal=isatty(STDIN_FILENO) && isatty(STDOUT_FILENO);
#endif
        if(!terminal) { std::cerr<<"Interactive terminal required. Use --demo or --help.\n";return 1; }
        return ui::runTerminal(*this);
    } catch(const std::exception& error) { std::cerr<<"Error: "<<error.what()<<'\n';return 1; }
}
} // namespace risktree
