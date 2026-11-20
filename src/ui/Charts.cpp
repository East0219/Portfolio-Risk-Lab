#include "ui/Charts.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <iomanip>
#include <sstream>

namespace risktree::ui {
using namespace ftxui;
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
    return canvas(canvas_)|size(WIDTH,EQUAL,width_)|size(HEIGHT,EQUAL,height_)|bgcolor(theme::card);
}
Element allocationRing(const std::vector<double>& boundaries,const std::vector<Color>& palette,const std::string& amount) {
    constexpr int width=19,height=9;
    auto sample=[&](double x,double halfRow) {
        double dx=(x+0.5-width/2.0)/(width/2.0),dy=(halfRow+0.5-height)/height;
        double radius=dx*dx+dy*dy;
        if(radius<0.40 || radius>1) return theme::card;
        double angle=std::atan2(dx,-dy)/(2*std::numbers::pi);
        if(angle<0) angle+=1;
        auto it=std::upper_bound(boundaries.begin(),boundaries.end(),angle);
        auto index=std::min(static_cast<std::size_t>(it-boundaries.begin()),boundaries.size()-1);
        return palette[index%palette.size()];
    };
    auto shade=[&](int x,int halfRow) {
        Color mixed=theme::card;
        int count=0;
        for(double dx:{-0.35,0.0,0.35})for(double dy:{-0.35,0.0,0.35})
            mixed=Color::Interpolate(1.f/++count,mixed,sample(x+dx,halfRow+dy));
        return mixed;
    };
    Elements rows;
    for(int y=0;y<height;++y) {
        Elements row;
        for(int x=0;x<width;++x) {
            const int offset=x-(width-static_cast<int>(amount.size()))/2;
            if(amount.size()<=10 && y==height/2 && offset>=0 && offset<static_cast<int>(amount.size())) {
                row.push_back(text(amount.substr(offset,1))|color(theme::ink)|bgcolor(theme::card));
                continue;
            }
            auto upper=shade(x,2*y),lower=shade(x,2*y+1);
            row.push_back(text(upper==lower ? " " : "▀")|color(upper)|bgcolor(lower));
        }
        rows.push_back(hbox(std::move(row)));
    }
    return vbox(std::move(rows));
}
}
