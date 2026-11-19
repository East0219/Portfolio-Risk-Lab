#pragma once
#include "AppController.hpp"
#include "ftxui.hpp"
#include <functional>
namespace risktree::ui {
ftxui::Component importScreen(AppController&, std::function<void()> back,
    std::vector<std::weak_ptr<ftxui::ComponentBase>>& inputs);
}
