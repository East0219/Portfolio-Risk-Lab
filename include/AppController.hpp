#pragma once
#include "ScenarioComparator.hpp"
#include <filesystem>
#include <string>
#include <vector>
namespace risktree {
enum class AppScreen { Dashboard, Portfolio, Historical, WhatIf, Comparison, Help };
struct AppState {
    Portfolio portfolio;
    std::vector<PriceSeries> history;
    std::optional<HistoricalAnalysis> historical;
    std::optional<PortfolioValuation> currentValuation;
    std::vector<PricePoint> valueCurve;
    std::vector<NamedScenario> scenarios;
    std::optional<ScenarioComparison> comparison;
    std::size_t revision=0;
    bool exampleData=true;
};
struct AppView { std::string title; std::vector<std::string> lines; std::string feedback; };
// View-independent application state; financial work is delegated to core engines.
class AppController {
public:
    AppController();
    int run(int argc,char* argv[]);
    [[nodiscard]] const AppState& state() const noexcept;
    [[nodiscard]] AppScreen screen() const noexcept;
    bool selectScreen(int index);
    bool replaceData(Portfolio portfolio,std::vector<PriceSeries> history,bool example=false);
    bool loadData(const std::filesystem::path& holdings,const std::filesystem::path& prices);
    bool resetDemo();
    bool addPosition(Position position, std::optional<PricePoint> first = {});
    bool editPrice(std::string_view ticker, std::string date, std::optional<double> close);
    bool updatePosition(std::string_view ticker,Position replacement,std::optional<PricePoint> quote = {});
    bool removePosition(std::string_view ticker);
    bool saveData(const std::filesystem::path& holdings,const std::filesystem::path& prices);
    [[nodiscard]] AppView view() const;
private:
    AppState state_;
    AppScreen screen_=AppScreen::Dashboard;
    std::string feedback_;
};
} // namespace risktree
