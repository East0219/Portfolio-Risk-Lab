#pragma once
#include "AppController.hpp"
#include "ftxui.hpp"
#include <functional>
namespace risktree::ui {
struct ContentViewport {
    int position=0;
    bool byClass=false;
    ftxui::Box allocationButton, simulatorButton, editButton, importButton;
    ftxui::Box contentBox, paneBox;
};
ftxui::Component makeAppComponent(AppController&,std::function<void()> onExit,
    std::function<ftxui::Dimensions()> dimensions = ftxui::Terminal::Size);
ftxui::Element renderAppView(const AppController&,int width,int height,
    ContentViewport* viewport = nullptr);
int runTerminal(AppController&);
}
