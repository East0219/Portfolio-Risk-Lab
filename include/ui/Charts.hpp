#pragma once
#include "ftxui.hpp"
#include <vector>

namespace risktree::ui {
namespace theme {
inline const auto paper=ftxui::Color::RGB(243,245,247), card=ftxui::Color::RGB(255,255,255),
    ink=ftxui::Color::RGB(23,41,61), grid=ftxui::Color::RGB(223,232,237),
    history=ftxui::Color::RGB(30,85,134), future=ftxui::Color::RGB(117,77,157),
    gain=ftxui::Color::RGB(16,112,82), loss=ftxui::Color::RGB(169,49,57),
    warning=ftxui::Color::RGB(135,81,19);
}
// Display-only formatting shared by analysis screens.
ftxui::ButtonOption actionStyle(bool primary=false);
std::string displayNumber(double value);
class LineChart {
public:
    LineChart(int width,int height);
    // Observations are equally spaced, normalized to [0,1]. Each colour
    // describes the segment ending at that observation.
    struct Sample {double level; ftxui::Color ink;};
    void curve(const std::vector<Sample>& samples,bool fill=false);
    ftxui::Element render() const;
private:
    struct Band {double coverage=0; ftxui::Color ink=theme::history;};
    int width_,height_;
    std::vector<Band> bands_;
};
ftxui::Element allocationRing(const std::vector<double>& boundaries,
    const std::vector<ftxui::Color>& palette,const std::string& amount);
}
