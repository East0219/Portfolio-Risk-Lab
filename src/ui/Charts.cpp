#include "ui/Charts.hpp"
#include <algorithm>
#include <utility>
#include <cmath>
#include <numbers>
#include <iomanip>
#include <sstream>

namespace risktree::ui {
using namespace ftxui;
namespace {
// FTXUI's canvas element replaces the entire terminal cell, including the
// background painted by its parent. Our plots only supply glyphs and ink.
class ChartCanvas final : public ftxui::Node {
public:
    explicit ChartCanvas(Canvas drawing):drawing_(std::move(drawing)) {
        requirement_.min_x=(drawing_.width()+1)/2;
        requirement_.min_y=(drawing_.height()+3)/4;
    }

    void Render(Screen& screen) override {
        const Box extent{box_.x_min,box_.x_min+requirement_.min_x-1,
                         box_.y_min,box_.y_min+requirement_.min_y-1};
        const Box visible=Box::Intersection(Box::Intersection(box_,extent),screen.stencil);
        for(int y=visible.y_min;y<=visible.y_max;++y) {
            for(int x=visible.x_min;x<=visible.x_max;++x) {
                const auto source=drawing_.GetCell(x-box_.x_min,y-box_.y_min);
                auto& target=screen.CellAt(x,y);
                target.character=source.character;
                if(source.foreground_color!=Color::Default)
                    target.foreground_color=source.foreground_color;
            }
        }
    }
private:
    Canvas drawing_;
};
}
ButtonOption actionStyle(bool primary) {
    auto style=ButtonOption::Ascii();
    style.transform=[primary](const EntryState& state){
        const auto bg=state.focused ? theme::ink : primary ? theme::history : theme::grid;
        return text(" "+state.label+" ")|color(primary || state.focused ? theme::card : theme::ink)|bgcolor(bg);
    };
    return style;
}
std::string displayNumber(double value) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    const double magnitude=std::abs(value);
    if(magnitude>=1e15 || (magnitude!=0 && magnitude<0.005)) {
        out<<std::scientific<<std::setprecision(2)<<value;
        return out.str();
    }
    out<<std::fixed<<std::setprecision(2)<<value;
    auto number=out.str();
    const std::size_t sign=number.starts_with('-') ? 1 : 0;
    for(auto end=number.find('.');end!=number.npos && end>sign+3;end-=3)
        number.insert(end-3,1,',');
    return number;
}
LineChart::LineChart(int width,int height)
    :width_(width),height_(height),canvas_(width*2,height*4) {}
void LineChart::curve(const std::vector<Sample>& samples) {
    int previousX=0,previousY=0;
    for(std::size_t i=0;i<samples.size();++i) {
        const auto& p=samples[i];
        const int x=samples.size()==1 ? width_ : std::lround(double(i)*(2*width_-1)/(samples.size()-1));
        const int y=std::lround((1-std::clamp(p.level,0.0,1.0))*(4*height_-1));
        if(i)canvas_.DrawPointLine(previousX,previousY,x,y,p.ink);
        canvas_.DrawPoint(x,y,true,p.ink);
        if(p.edited)canvas_.DrawPointCircle(x,y,2,p.ink);
        previousX=x;previousY=y;
    }
}
Element LineChart::render() const {
    return std::make_shared<ChartCanvas>(canvas_)|size(WIDTH,EQUAL,width_)|size(HEIGHT,EQUAL,height_);
}
Element allocationRing(const std::vector<double>& boundaries,const std::vector<Color>& palette,const std::string& amount) {
    // Original dashboard geometry: 54 by 48 Braille dots (27 by 12 cells).
    Canvas ring(54,48);
    if(!boundaries.empty() && !palette.empty()) {
        for(int y=0;y<ring.height();++y) {
            for(int x=0;x<ring.width();++x) {
                const double dx=(x-26.5)/26,dy=(y-23.5)/23;
                const double radius=dx*dx+dy*dy;
                if(radius<0.43 || radius>1)continue;
                double turn=std::atan2(dx,-dy)/(2*std::numbers::pi);
                if(turn<0)turn+=1;
                const auto end=std::upper_bound(boundaries.begin(),boundaries.end(),turn);
                const auto index=std::min(static_cast<std::size_t>(end-boundaries.begin()),boundaries.size()-1);
                ring.DrawPoint(x,y,true,palette[index%palette.size()]);
            }
        }
    }
    if(amount.size()<=16)ring.DrawText(27-static_cast<int>(amount.size()),24,amount,theme::ink);
    return std::make_shared<ChartCanvas>(std::move(ring));
}
}
