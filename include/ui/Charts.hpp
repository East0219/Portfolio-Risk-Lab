#pragma once
#include "ftxui.hpp"
#include <vector>

namespace risktree::ui {
namespace theme {
inline const auto paper=ftxui::Color::RGB(247,246,242), card=ftxui::Color::RGB(255,255,255),
    ink=ftxui::Color::RGB(33,44,62), grid=ftxui::Color::RGB(200,208,218),
    history=ftxui::Color::RGB(40,89,186), future=ftxui::Color::RGB(113,75,166),
    gain=ftxui::Color::RGB(16,112,82), loss=ftxui::Color::RGB(169,49,57),
    warning=ftxui::Color::RGB(135,81,19);
}
// Display-only formatting shared by analysis screens.
std::string displayNumber(double value);
class LineChart {
public:
    LineChart(int width,int height);
    void line(int x0,int y0,int x1,int y1,ftxui::Color ink);
    void mark(int x,int y,std::string symbol,ftxui::Color ink);
    ftxui::Element render() const;
private:
    struct Cell {unsigned edges=0; std::string symbol; ftxui::Color ink;};
    int width_,height_;
    std::vector<Cell> cells_;
};
ftxui::Element allocationRing(const std::vector<double>& boundaries,
    const std::vector<ftxui::Color>& palette,const std::string& amount);
}
