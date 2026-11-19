#pragma once
#include "AppController.hpp"
#include "ftxui.hpp"
#include <functional>

namespace risktree::ui {
class ScenarioComparisonScreen {
public:
    explicit ScenarioComparisonScreen(const AppController& app);
    void refresh();
    ftxui::Component component(std::function<ftxui::Dimensions()> dimensions);
private:
    struct State;
    std::shared_ptr<State> state_;
};
}
