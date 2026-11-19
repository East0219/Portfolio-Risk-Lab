#pragma once
#include "AppController.hpp"
#include "ftxui.hpp"
#include <functional>
#include <memory>
namespace risktree::ui {
struct PortfolioForm { std::string ticker,quantity,averageCost,assetClass{},date{},close{}; };
enum class PortfolioAction { Add, Change, Delete, Save, Load, Demo, New, SetPrice, DeletePrice };
// UI input/confirmation only; Portfolio and AppController own financial logic.
class PortfolioScreen {
public:
    explicit PortfolioScreen(AppController&);
    void refresh();
    void openImport();
    void select(std::size_t index);
    void setForm(PortfolioForm);
    [[nodiscard]] PortfolioForm form() const;
    void setPaths(std::string holdings,std::string prices);
    bool stage(PortfolioAction);
    bool confirm();
    void cancel();
    [[nodiscard]] bool pending() const;
    [[nodiscard]] const std::string& feedback() const;
    [[nodiscard]] bool typing() const;
    ftxui::Component component(std::function<void()> back);
private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};
}
