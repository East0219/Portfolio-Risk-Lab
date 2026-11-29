#include "Language.hpp"
#include "AppController.hpp"
#include "CsvStorage.hpp"
#include "ui/AppTerminal.hpp"
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <iomanip>
#include <cstdio>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string_view>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif
namespace risktree {
namespace {
#ifdef _WIN32
// The output code page belongs to the attached console and is shared with the calling shell.
class ConsoleOutputEncoding {
public:
    ConsoleOutputEncoding() {
        DWORD mode;
        if (!GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode) &&
            !GetConsoleMode(GetStdHandle(STD_ERROR_HANDLE), &mode)) return;
        const UINT previous = GetConsoleOutputCP();
        if (previous && previous != CP_UTF8 && SetConsoleOutputCP(CP_UTF8)) previous_ = previous;
    }
    ~ConsoleOutputEncoding() {
        if (previous_) {
            std::fflush(stdout);
            std::fflush(stderr);
            SetConsoleOutputCP(previous_);
        }
    }
private:
    UINT previous_ = 0;
};
#endif
// Keep staging and backups beside each destination so renames stay on its volume.
class CsvReplacement {
public:
    explicit CsvReplacement(std::filesystem::path destination)
        : destination_(std::move(destination)) {
        const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
        for(unsigned attempt=0;attempt<100;++attempt) {
            auto scratch=destination_.parent_path()/(".risktree-save-"+std::to_string(stamp)+"-"+std::to_string(attempt));
            if(createStagingDirectory(scratch)) {
                scratch_=std::move(scratch);
                return;
            }
        }
        throw std::runtime_error("Could not reserve a CSV staging directory");
    }
    CsvReplacement(const CsvReplacement&)=delete;
    CsvReplacement& operator=(const CsvReplacement&)=delete;
    ~CsvReplacement() {
        if(backedUp_)return;
        std::error_code error;
        std::filesystem::remove(staged(),error);
        std::filesystem::remove(scratch_,error);
    }
    std::filesystem::path staged() const {return scratch_/"new.csv";}
    void install() {
        validateDestination(destination_);
        if(std::filesystem::exists(destination_)) {
#ifndef _WIN32
            const auto permissions=std::filesystem::status(destination_).permissions();
            std::filesystem::permissions(staged(),permissions,std::filesystem::perm_options::replace);
#endif
            std::filesystem::rename(destination_,backup());
            backedUp_=true;
        }
        std::filesystem::rename(staged(),destination_);
        installed_=true;
    }
    std::error_code rollback() {
        std::error_code error;
        if(installed_)std::filesystem::remove(destination_,error);
        if(!error && backedUp_) {
            std::filesystem::rename(backup(),destination_,error);
            if(!error)backedUp_=false;
        }
        return error;
    }
    void finish() {
        std::error_code error;
        if(backedUp_ && std::filesystem::remove(backup(),error))backedUp_=false;
    }
    std::filesystem::path backup() const {return scratch_/"previous.csv";}
    static void validateDestination(const std::filesystem::path& path) {
        const auto status=std::filesystem::symlink_status(path);
        if(std::filesystem::exists(status) && !std::filesystem::is_regular_file(status))
            throw std::invalid_argument(tr("CSV destination must be a regular file"));
    }
private:
    static bool createStagingDirectory(const std::filesystem::path& path) {
#ifdef _WIN32
        return std::filesystem::create_directory(path);
#else
        // Staged data and backups carry the same privacy needs as the originals.
        if(::mkdir(path.c_str(),S_IRWXU)==0)return true;
        const int error=errno;
        if(error==EEXIST)return false;
        throw std::filesystem::filesystem_error("Could not create CSV staging directory",path,
                                                std::error_code(error,std::generic_category()));
#endif
    }
    std::filesystem::path destination_,scratch_;
    bool backedUp_=false,installed_=false;
};
void revisePrice(std::vector<PriceSeries>& history,std::string_view ticker,const std::string& date,std::optional<double> close) {
    auto series = std::find_if(history.begin(), history.end(), [&](const auto& item){ return item.ticker() == ticker; });
    if (series == history.end()) throw std::invalid_argument(tr("Select a holding"));
    auto points = series->points();
    auto day = std::lower_bound(points.begin(), points.end(), date,
        [](const PricePoint& point, const std::string& key){ return point.date < key; });
    if (day != points.end() && day->date == date) {
        if (close) day->close = *close;
        else points.erase(day);
    } else if (close) points.insert(day, {date, *close});
    else throw std::invalid_argument(tr("Date does not exist"));
    *series = PriceSeries(std::string(ticker), std::move(points));
}
std::string number(double value) { std::ostringstream s;s<<std::fixed<<std::setprecision(2)<<value;return s.str(); }
}
AppController::AppController() { if(!resetDemo()) throw std::runtime_error(feedback_); }
const AppState& AppController::state() const noexcept { return state_; }
AppScreen AppController::screen() const noexcept { return screen_; }
bool AppController::selectScreen(int index) {
    if(index<0 || index>5) { feedback_="Invalid screen index";return false; }
    screen_=static_cast<AppScreen>(index);return true;
}
bool AppController::replaceData(Portfolio portfolio,std::vector<PriceSeries> history,bool example) {
    try {
        AppState next;next.portfolio=std::move(portfolio);next.history=std::move(history);next.exampleData=example;
        RiskAnalyzer analyzer(next.portfolio,next.history);
        if(!next.portfolio.empty() && analyzer.empty()) throw std::invalid_argument("No common historical dates for holdings");
        next.historical=analyzer.analyze(0,analyzer.size());
        if(next.historical) {
            next.valueCurve=analyzer.values().points();
            std::vector<PriceQuote> quotes;
            for(const auto& position:next.portfolio.positions())
                for(const auto& series:next.history)
                    if(series.ticker()==position.ticker)
                        quotes.push_back({position.ticker,series.at(*series.findDate(next.historical->endDate)).close});
            next.currentValuation=next.portfolio.evaluate(quotes);
            ScenarioEngine engine(next.portfolio,next.history);
            next.scenarios=defaultScenarios(engine);
            next.comparison=ScenarioComparator::compare(next.scenarios);
        }
        next.revision=state_.revision+1;
        state_=std::move(next);feedback_=example ? "Loaded synthetic example data" : "Portfolio updated";return true;
    } catch(const std::exception& error) { feedback_="Error: "+std::string(error.what());return false; }
}
bool AppController::loadData(const std::filesystem::path& holdings,const std::filesystem::path& prices) {
    try {
        bool synthetic=false;
        auto portfolio=CsvStorage::loadPortfolio(holdings,&synthetic);
        return replaceData(std::move(portfolio),CsvStorage::loadPrices(prices),synthetic);
    }
    catch(const std::exception& error) { feedback_="Error: "+std::string(error.what());return false; }
}
bool AppController::editPrice(std::string_view ticker, std::string date, std::optional<double> close) {
    try {
        auto history = state_.history;
        revisePrice(history,ticker,date,close);
        if (!replaceData(state_.portfolio, std::move(history), state_.exampleData)) return false;
        feedback_ = tr("Price history updated");
        return true;
    } catch(const std::exception& e) { feedback_="Error: "+std::string(e.what());return false; }
}
bool AppController::addPosition(Position position, std::optional<PricePoint> first) {
    try {
        auto next=state_.portfolio;
        auto history=state_.history;
        if(first) {
            const auto existing=std::find_if(history.begin(),history.end(),[&](const auto& series){
                return series.ticker()==position.ticker;
            });
            if(existing==history.end())history.emplace_back(position.ticker,std::vector<PricePoint>{*first});
            else if(existing->empty())existing->append(*first);
            else throw std::invalid_argument(tr("History exists; leave initial price empty"));
        }
        next.add(std::move(position));
        if(!replaceData(std::move(next),std::move(history),state_.exampleData)) return false;
        feedback_="Position added";return true;
    } catch(const std::exception& e) { feedback_="Error: "+std::string(e.what());return false; }
}
bool AppController::updatePosition(std::string_view ticker,Position replacement,std::optional<PricePoint> quote) {
    try {
        auto next=state_.portfolio;
        next.update(ticker,replacement);
        auto history=state_.history;
        if(replacement.ticker!=ticker) {
            const auto source=std::find_if(history.begin(),history.end(),[&](const auto& s){return s.ticker()==ticker;});
            const auto dest=std::find_if(history.begin(),history.end(),[&](const auto& s){return s.ticker()==replacement.ticker;});
            if(source!=history.end() && dest==history.end()) *source=PriceSeries(replacement.ticker,source->points());
        }
        if(quote)revisePrice(history,replacement.ticker,quote->date,quote->close);
        if(!replaceData(std::move(next),std::move(history),state_.exampleData))return false;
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
        if((std::filesystem::is_symlink(holdings) && !std::filesystem::exists(holdings)) ||
           (std::filesystem::is_symlink(prices) && !std::filesystem::exists(prices)))
            throw std::invalid_argument(tr("CSV destination must be a regular file"));
        CsvReplacement::validateDestination(holdingsDestination);
        CsvReplacement::validateDestination(pricesDestination);
        CsvReplacement holdingsFile(holdingsDestination),pricesFile(pricesDestination);
        CsvStorage::savePortfolio(holdingsFile.staged(),state_.portfolio,state_.exampleData);
        CsvStorage::savePrices(pricesFile.staged(),state_.history);
        try {
            holdingsFile.install();
            if(std::filesystem::exists(pricesDestination) &&
               std::filesystem::equivalent(holdingsDestination,pricesDestination))
                throw std::invalid_argument("Holdings and prices must use different files");
            pricesFile.install();
        } catch(const std::exception& error) {
            const auto pricesError=pricesFile.rollback();
            const auto holdingsError=holdingsFile.rollback();
            if(pricesError || holdingsError) {
                std::string detail=tr("CSV rollback failed. Check these paths: ");
                for(const auto& path:{holdingsFile.backup(),pricesFile.backup()}) {
                    const auto utf8=path.u8string();
                    detail.append(utf8.begin(),utf8.end());
                    detail.push_back(' ');
                }
                throw std::runtime_error(detail+error.what());
            }
            throw;
        }
        holdingsFile.finish();
        pricesFile.finish();
        feedback_="Saved both CSV files";return true;
    } catch(const std::exception& e) { feedback_="Error: "+std::string(e.what());return false; }
}
bool AppController::resetDemo() {
    Portfolio p{{{"DEMO_A",10,90,"Equity"},{"DEMO_B",5,180,"Bond fund"},{"DEMO_C",20,45,"Equity"}}};
    return replaceData(std::move(p),{
        PriceSeries::synthetic("DEMO_A","2026-01-01",60,100,42),
        PriceSeries::synthetic("DEMO_B","2026-01-01",60,200,43),
        PriceSeries::synthetic("DEMO_C","2026-01-01",60,50,44)},true);
}
AppView AppController::view() const {
    static const char* titles[]={"Dashboard","Portfolio","Historical Analysis","What-if Simulator","Scenario Comparison","Help / Exit"};
    AppView v{tr(titles[static_cast<int>(screen_)]),{},localizedStatus(feedback_)};
    v.lines.push_back(state_.exampleData ? tr("SYNTHETIC EXAMPLE DATA - not real market prices") : tr("Imported portfolio data"));
    if(screen_==AppScreen::Help) {
        v.lines.insert(v.lines.end(),{tr("1-6: switch screens when not typing | arrows: menu | Tab: focus"), tr("h / ?: help | Esc: Dashboard | q / Ctrl-C: exit"),
            tr("PageUp/PageDown: scroll content | Home/End: first/last content (outside CSV inputs)"),
            tr("CSV fields accept paths. Load validates both files before replacing state."),
            tr("Demo restores synthetic data. Resize redraws automatically; small terminals show a notice."),
            tr("What-if assumptions only, not forecasts. Fixed holdings; no fees/taxes/dividends."),
            tr("2 opens the portfolio editor; select holding, edit fields, action, then confirm."),
            tr("3 opens date inputs and the MDD chart."),
            tr("4 opens assumptions, future paths and contribution details.")});return v;
    }
    if(!state_.historical) { v.lines.push_back(tr("No holdings / no analysis available"));return v; }
    const auto& h=*state_.historical;
    if(screen_==AppScreen::Dashboard || screen_==AppScreen::Historical) {
        v.lines.push_back(h.startDate+" -> "+h.endDate);
        v.lines.push_back(tr("Portfolio value: ")+number(h.endValue)+tr(" | Period return: ")+number(h.returnRate*100)+"%");
        v.lines.push_back(tr("MDD: ")+number(h.risk.maxDrawdown*100)+"% | "+h.drawdownPeakDate+" -> "+h.drawdownTroughDate);
        if(screen_==AppScreen::Historical) {
            v.lines.push_back(tr("Select dates and view the MDD chart"));
            if(language()==Language::English) v.lines.push_back(h.drawdownDescription);
            else if(h.risk.maxDrawdown==0)
                v.lines.push_back(tr("No drawdown in the selected observations; reference date ")+h.startDate);
            else v.lines.push_back(tr("Peak ")+h.drawdownPeakDate+" ("+number(h.drawdownPeakValue)+
                tr(") -> trough ")+h.drawdownTroughDate+" ("+number(h.drawdownTroughValue)+")");
        }
    }
    if(screen_==AppScreen::Portfolio) {
        v.lines.push_back(tr("Edit holdings and save/load CSV files"));
        for(const auto& p:state_.portfolio.positions()) v.lines.push_back(p.ticker+tr(" | quantity ")+number(p.quantity)+tr(" | average cost ")+number(p.averageCost));
    }
    if(screen_==AppScreen::WhatIf) v.lines.push_back(tr("Change assumptions and view future paths"));
    if(screen_==AppScreen::WhatIf || screen_==AppScreen::Comparison)
        for(const auto& row:state_.comparison->rows) v.lines.push_back(tr(row.name)+tr(" | final ")+number(row.summary.after.totalValue)+
            tr(" | change ")+number(row.summary.returnRate*100)+tr("% | MDD ")+number(row.summary.risk.maxDrawdown*100)+"%");
    return v;
}
int AppController::run(int argc,char* argv[]) {
#ifdef _WIN32
    ConsoleOutputEncoding encoding;
#endif
    try {
        if(argc==2 && std::string_view(argv[1])=="--help") {
            std::cout<<tr("RiskTree | Usage: risktree [--help|--demo]\n")
                <<tr("No arguments: FTXUI terminal. Demo: synthetic offline analysis, no terminal needed.\n");return 0;
        }
        if(argc==2 && std::string_view(argv[1])=="--demo") {
            if(!resetDemo()) throw std::runtime_error(feedback_);
            selectScreen(0);for(const auto& line:view().lines) std::cout<<line<<'\n';
            selectScreen(4);for(const auto& line:view().lines) std::cout<<line<<'\n';return 0;
        }
        if(argc!=1) { std::cerr<<tr("Invalid arguments. Use --help.\n");return 1; }
#ifdef _WIN32
        const bool terminal=_isatty(_fileno(stdin)) && _isatty(_fileno(stdout));
#else
        const bool terminal=isatty(STDIN_FILENO) && isatty(STDOUT_FILENO);
#endif
        if(!terminal) { std::cerr<<tr("Interactive terminal required. Use --demo or --help.\n");return 1; }
        return ui::runTerminal(*this);
    } catch(const std::exception& error) { std::cerr<<tr("Error: ")<<error.what()<<'\n';return 1; }
}
} // namespace risktree
