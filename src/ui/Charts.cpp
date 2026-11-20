#include "ui/Charts.hpp"
#include <algorithm>
#include <array>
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
void LineChart::label(int column,int row,const std::string& value) {
    canvas_.DrawText(column*2,row*4,value,theme::ink);
}
Element LineChart::render() const {
    return std::make_shared<ChartCanvas>(canvas_)|size(WIDTH,EQUAL,width_)|size(HEIGHT,EQUAL,height_);
}
namespace {
class AllocationRing final : public ftxui::Node {
public:
    AllocationRing(std::vector<double> boundaries,std::vector<Color> palette,std::string amount)
        :boundaries_(std::move(boundaries)),palette_(std::move(palette)),amount_(std::move(amount)) {
        requirement_.min_x=27;
        requirement_.min_y=12;
    }
    void Render(Screen& screen) override {
        const auto visible=Box::Intersection(box_,screen.stencil);
        for(int y=std::max(0,visible.y_min-box_.y_min);y<12 && y<=visible.y_max-box_.y_min;++y) {
            for(int x=std::max(0,visible.x_min-box_.x_min);x<27 && x<=visible.x_max-box_.x_min;++x) {
                auto& cell=screen.CellAt(box_.x_min+x,box_.y_min+y);
                paint(cell,x,y);
                const int offset=x-(27-static_cast<int>(amount_.size()))/2;
                if(y==6 && amount_.size()<=16 && offset>=0 && offset<static_cast<int>(amount_.size())) {
                    cell.character=amount_.substr(offset,1);
                    cell.foreground_color=theme::ink;
                }
            }
        }
    }
private:
    Color sample(double x,double y,Color background) const {
        const double dx=(x-13.5)/13,dy=(y-6)/5.75;
        const double radius=dx*dx+dy*dy;
        if(radius<0.43 || radius>1 || boundaries_.empty() || palette_.empty())return background;
        double turn=std::atan2(dx,-dy)/(2*std::numbers::pi);
        if(turn<0)turn+=1;
        const auto it=std::upper_bound(boundaries_.begin(),boundaries_.end(),turn);
        const auto index=std::min(static_cast<std::size_t>(it-boundaries_.begin()),boundaries_.size()-1);
        return palette_[index%palette_.size()];
    }
    void paint(Cell& cell,int x,int y) const {
        // A terminal cell has two colours. Fit an eighth-block boundary to
        // the sampled edge, then average coverage on either side of the cut.
        std::array<Color,64> samples;
        std::array<int,8> columns{},bottomRows{};
        int matches=0;
        for(int row=0;row<8;++row)for(int col=0;col<8;++col) {
            auto& ink=samples[row*8+col];
            ink=sample(x+(col+0.5)/8,y+(row+0.5)/8,cell.background_color);
            if(ink==samples.front()){++matches;++columns[col];++bottomRows[7-row];}
        }
        if(matches==64) {
            cell.character=" ";cell.background_color=samples.front();return;
        }
        int bestError=64,cut=4;
        bool vertical=false;
        for(bool left:{false,true}) {
            int inside=0;
            for(int n=1;n<8;++n) {
                inside+=(left ? columns : bottomRows)[n-1];
                const int misses=8*n-inside+matches-inside;
                const int error=std::min(misses,64-misses);
                if(error<bestError){bestError=error;cut=n;vertical=left;}
            }
        }
        // Diagonal half cells avoid stair steps on the sloped arcs.
        int diagonal=0;
        for(int slope:{1,-1}) {
            int misses=0;
            for(int row=0;row<8;++row)for(int col=0;col<8;++col) {
                const bool lower=row>=(slope==1 ? col : 7-col);
                misses+=lower!=(samples[row*8+col]==samples.front());
            }
            const int error=std::min(misses,64-misses);
            if(error<bestError){bestError=error;diagonal=slope;}
        }
        std::array<Color,2> inks;
        std::array<int,2> counts{};
        for(int row=0;row<8;++row)for(int col=0;col<8;++col) {
            const int side=diagonal ? row>=(diagonal==1 ? col : 7-col) : (vertical ? col : 7-row)<cut;
            const auto ink=samples[row*8+col];
            if(++counts[side]==1)inks[side]=ink;
            else if(inks[side]!=ink)inks[side]=Color::Interpolate(1.f/counts[side],inks[side],ink);
        }
        static constexpr const char* leftBlocks[]={"","▏","▎","▍","▌","▋","▊","▉"};
        static constexpr const char* lowerBlocks[]={"","▁","▂","▃","▄","▅","▆","▇"};
        cell.character=diagonal==1 ? "◣" : diagonal==-1 ? "◢" : (vertical ? leftBlocks : lowerBlocks)[cut];
        cell.foreground_color=inks[1];cell.background_color=inks[0];
    }
    std::vector<double> boundaries_;
    std::vector<Color> palette_;
    std::string amount_;
};
}
Element allocationRing(const std::vector<double>& boundaries,const std::vector<Color>& palette,const std::string& amount) {
    return std::make_shared<AllocationRing>(boundaries,palette,amount);
}
}
