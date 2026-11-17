#pragma once
#include "AppController.hpp"
#include "ftxui.hpp"
#include <functional>
#include <memory>
namespace risktree::ui {
struct HistoricalPlotPoint {
    std::size_t index;
    int x,y;
    bool drawdown,peak,trough;
};
// Presentation only: all risk/return calculations are delegated to RiskAnalyzer.
class HistoricalAnalysisScreen {
public:
    explicit HistoricalAnalysisScreen(const AppController&);
    void refresh();
    bool setDates(std::string first,std::string last);
    bool apply();
    [[nodiscard]] const std::optional<HistoricalAnalysis>& analysis() const;
    [[nodiscard]] const std::string& feedback() const;
    [[nodiscard]] bool typing() const;
    [[nodiscard]] std::vector<HistoricalPlotPoint> plot(int width,int height) const;
    [[nodiscard]] ftxui::Element render(int width,int height) const;
    ftxui::Component component(std::function<void()> back,
        std::function<ftxui::Dimensions()> dimensions=ftxui::Terminal::Size);
private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};
}
