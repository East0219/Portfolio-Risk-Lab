#include "ui/Charts.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <iomanip>
#include <sstream>

namespace risktree::ui {
using namespace ftxui;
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
LineChart::LineChart(int width,int height):width_(width),height_(height),cells_(width*height) {}

void LineChart::line(int x,int y,int endX,int endY,Color ink) {
    // Join neighbouring cells with reciprocal edges, including vertical
    // excursions when several observations project onto the same column.
    auto step=[&](int dx,int dy,unsigned outgoing,unsigned incoming) {
        auto& from=cells_.at(y*width_+x);
        from.edges|=outgoing; from.ink=ink;
        x+=dx; y+=dy;
        auto& to=cells_.at(y*width_+x);
        to.edges|=incoming; to.ink=ink;
    };
    const int startX=x,startY=y;
    for(;x<endX;) {
        const int nextY=startY+static_cast<int>(std::lround(double(x+1-startX)*(endY-startY)/(endX-startX)));
        step(1,0,2,1);
        while(y<nextY) step(0,1,8,4);
        while(y>nextY) step(0,-1,4,8);
    }
    while(y<endY) step(0,1,8,4);
    while(y>endY) step(0,-1,4,8);
}
void LineChart::mark(int x,int y,std::string symbol,Color ink) {
    auto& cell=cells_.at(y*width_+x);
    cell.symbol=std::move(symbol);cell.ink=ink;
}
Element LineChart::render() const {
    static constexpr const char* strokes[]={" ","─","─","─","│","╯","╰","┴","│","╮","╭","┬","│","┤","├","┼"};
    Elements rows;
    for(int y=0;y<height_;++y) {
        Elements runs;
        for(int x=0;x<width_;) {
            const auto ink=cells_[y*width_+x].ink;
            std::string run;
            do {
                const auto& cell=cells_[y*width_+x++];
                run+=cell.symbol.empty() ? strokes[cell.edges] : cell.symbol;
            } while(x<width_ && cells_[y*width_+x].ink==ink);
            runs.push_back(text(std::move(run))|color(ink));
        }
        rows.push_back(hbox(std::move(runs)));
    }
    return vbox(std::move(rows))|bgcolor(theme::card)|size(WIDTH,EQUAL,width_)|size(HEIGHT,EQUAL,height_);
}
Element allocationRing(const std::vector<double>& boundaries,const std::vector<Color>& palette,const std::string& amount) {
    constexpr int width=27,height=13;
    auto shade=[&](int x,int halfRow) {
        double dx=(x-13)/13.0,dy=(halfRow-12.5)/12.5;
        double radius=dx*dx+dy*dy;
        if(radius<0.40 || radius>1) return theme::card;
        double angle=std::atan2(dx,-dy)/(2*std::numbers::pi);
        if(angle<0) angle+=1;
        auto it=std::upper_bound(boundaries.begin(),boundaries.end(),angle);
        auto index=std::min(static_cast<std::size_t>(it-boundaries.begin()),boundaries.size()-1);
        return palette[index%palette.size()];
    };
    Elements rows;
    for(int y=0;y<height;++y) {
        Elements row;
        for(int x=0;x<width;++x) {
            const int offset=x-(width-static_cast<int>(amount.size()))/2;
            if(y==height/2 && offset>=0 && offset<static_cast<int>(amount.size())) {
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
