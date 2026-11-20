#pragma once
#include "AppController.hpp"
#include "ftxui.hpp"
#include <functional>

namespace risktree::ui {
class ScenarioComparisonScreen {
public:
    explicit ScenarioComparisonScreen(const AppController& app);
    void refresh(std::shared_ptr<const ScenarioResult> custom={});
    ftxui::Component component(std::function<ftxui::Dimensions()> dimensions);
private:
    struct State;
    std::shared_ptr<State> state_;
};
}
