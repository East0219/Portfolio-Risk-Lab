#pragma once
#include "AppController.hpp"
#include "ftxui.hpp"
#include <functional>
#include <memory>
namespace risktree::ui {
struct WhatIfCurvePoint { std::string date; double value; bool future; };
// Presentation/input only; financial calculations belong to ScenarioEngine.
class WhatIfScreen {
public:
    explicit WhatIfScreen(const AppController&);
    void refresh();
    void endDrag();
    bool cancelHistoricalDrag();
    [[nodiscard]] std::shared_ptr<const ScenarioResult> latestCustom() const;
    bool setPastPrice(std::size_t observation,std::optional<double> price);
    [[nodiscard]] double pastDrawdown() const;
    bool setPreset(ScenarioPreset);
    bool setPattern(ScenarioPattern);
    bool setChange(std::string_view ticker,std::string percent);
    void selectTicker(std::size_t index);
    bool apply();
    bool setTarget(int day,std::optional<double> price);
    ftxui::Element timeline(int width,int rows,bool showValueCurve=true) const;
    [[nodiscard]] bool typing() const;
    [[nodiscard]] const std::string& feedback() const;
    [[nodiscard]] const std::optional<ScenarioResult>& result() const;
    [[nodiscard]] const std::optional<ScenarioSummary>& summary() const;
    [[nodiscard]] const std::vector<WhatIfCurvePoint>& curve() const;
    [[nodiscard]] ftxui::Element renderOverview(int width,int height=24) const;
    ftxui::Component component(std::function<void()> back,
        std::function<ftxui::Dimensions()> dimensions=ftxui::Terminal::Size);
private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};
}
