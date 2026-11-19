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
    :width_(width),height_(height),bands_(width*height*32) {}

void LineChart::curve(const std::vector<Sample>& points,bool fill) {
    if(points.empty()) return;
    const int last=static_cast<int>(points.size())-1;
    // Harmonic-mean tangents give a C1 monotone Hermite interpolant.
    // Reversals have zero slope, so a stroke cannot invent a higher peak.
    auto tangent=[&](int i) {
        if(last==0)return 0.0;
        if(i==0)return points[1].level-points[0].level;
        if(i==last)return points[i].level-points[i-1].level;
        const double a=points[i].level-points[i-1].level;
        const double b=points[i+1].level-points[i].level;
        return a*b<=0 ? 0.0 : 2*a*b/(a+b);
    };
    auto at=[&](double position) {
        const int i=static_cast<int>(position);
        if(i>=last)return points.back().level;
        const double t=position-i,u=1-t;
        return std::lerp(points[i].level,points[i+1].level,t*t*(3-2*t))
            +t*u*(u*tangent(i)-t*tangent(i+1));
    };
    const double scale=double(last)/std::max(1,width_-1);
    for(int sx=0;sx<width_*4;++sx) {
        if(!last && sx/4!=width_/2)continue;
        const double x=(sx+0.5)/4-0.5;
        const double left=std::clamp((x-0.125)*scale,0.0,double(last));
        const double right=std::clamp((x+0.125)*scale,0.0,double(last));
        double lo=at(left),hi=at(right);
        if(lo>hi)std::swap(lo,hi);
        // Keep extrema even when several observations occupy a single column.
        for(int i=static_cast<int>(std::ceil(left));i<=right;++i) {
            lo=std::min(lo,points[i].level);hi=std::max(hi,points[i].level);
        }
        const double top=(1-hi)*(height_*8-5)+2,bottom=(1-lo)*(height_*8-5)+2;
        const auto ink=points[std::clamp(static_cast<int>(std::ceil(x*scale)),0,last)].ink;
        for(int y=0;y<height_*8;++y) {
            const auto distance=std::max({0.0,top-y,y-bottom});
            double coverage=std::clamp(1.35-distance/1.45,0.0,1.0);
            if(fill && y>bottom)coverage=std::max(coverage,0.14-0.08*y/(height_*8));
            auto& band=bands_[y*width_*4+sx];
            if(coverage>band.coverage)band={coverage,ink};
        }
    }
}
Element LineChart::render() const {
    // Fit a two-colour glyph to a 4 x 8 coverage tile. Diagonals can cross
    // a cell at an angle; rectangular tiles alone leave visible stair steps.
    struct Mask {std::string glyph;std::array<bool,32> on{};int count=0;};
    static const auto masks=[]{
        std::vector<Mask> out;
        auto add=[&](std::string glyph,auto inside){
            Mask mask{std::move(glyph)};
            for(int y=0;y<8;++y)for(int x=0;x<4;++x) {
                const bool on=inside((x+0.5)/4,(y+0.5)/8);
                mask.on[4*y+x]=on;mask.count+=on;
            }
            out.push_back(std::move(mask));
        };
        const char* lower[]={"▁","▂","▃","▄","▅","▆","▇"};
        for(int i=1;i<=7;++i)add(lower[i-1],[i](double,double y){return y>=1-i/8.;});
        add("▌",[](double x,double){return x<0.5;});
        add("◢",[](double x,double y){return x+y>1;});
        add("◣",[](double x,double y){return y>x;});
        add("╱",[](double x,double y){return std::abs(x+y-1)<0.16;});
        add("╲",[](double x,double y){return std::abs(x-y)<0.16;});
        add("─",[](double,double y){return std::abs(y-0.5)<0.10;});
        return out;
    }();
    Elements rows;
    for(int row=0;row<height_;++row) {
        Elements cells;
        for(int x=0;x<width_;++x) {
            std::array<double,32> tile;
            double sum=0,peak=0;
            Color ink=theme::history;
            for(int i=0;i<32;++i) {
                const auto& b=bands_[((row*8+i/4)*width_+x)*4+i%4];
                tile[i]=b.coverage;sum+=b.coverage;
                if(b.coverage>peak){peak=b.coverage;ink=b.ink;}
            }
            if(peak==0){cells.push_back(text(" "));continue;}
            const Mask* best=nullptr;
            double score=-1,fg=0,bg=0;
            for(const auto& mask:masks) {
                double on=0;
                for(int i=0;i<32;++i)if(mask.on[i])on+=tile[i];
                const double foreground=on/mask.count,background=(sum-on)/(32-mask.count);
                const double quality=on*foreground+(sum-on)*background;
                if(quality>score){best=&mask;score=quality;fg=foreground;bg=background;}
            }
            auto shade=[&](double amount){return Color::Interpolate(std::clamp(amount,0.0,1.0),theme::card,ink);};
            cells.push_back(text(best->glyph)|color(shade(fg))|bgcolor(shade(bg)));
        }
        rows.push_back(hbox(std::move(cells)));
    }
    return vbox(std::move(rows))|bgcolor(theme::card)|size(WIDTH,EQUAL,width_)|size(HEIGHT,EQUAL,height_);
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
