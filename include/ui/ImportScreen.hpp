#pragma once
#include "AppController.hpp"
#include "ftxui.hpp"
#include <functional>
namespace risktree::ui {
struct FilePicker {
    ftxui::Component view;
    std::function<void()> refresh;
};
FilePicker filePicker(bool allowWorkbook,std::function<void(std::string)> select,
                      std::function<void()> back);
ftxui::Component importScreen(AppController&, std::function<void()> back,
    std::vector<std::weak_ptr<ftxui::ComponentBase>>& inputs);
}
