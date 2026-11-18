#pragma once
#include "AppController.hpp"
#include "ftxui.hpp"

namespace risktree::ui {

// Reads live application snapshots; does not duplicate financial calculations.
class DashboardScreen {
public:
    explicit DashboardScreen(const AppController& app):app_(app) {}
    [[nodiscard]] ftxui::Element render(int width, bool byClass = false) const;
private:
    const AppController& app_;
};

} // namespace risktree::ui
