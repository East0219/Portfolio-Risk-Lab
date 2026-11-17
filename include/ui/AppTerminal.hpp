#pragma once
#include "AppController.hpp"
#include "ftxui.hpp"
#include <functional>
namespace risktree::ui {
ftxui::Component makeAppComponent(AppController&,std::function<void()> onExit);
ftxui::Element renderAppView(const AppController&,int width,int height);
int runTerminal(AppController&);
}
