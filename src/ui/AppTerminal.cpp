#include "ui/AppTerminal.hpp"
#include "ui/DashboardScreen.hpp"
#include "ui/PortfolioScreen.hpp"
#include "ui/HistoricalAnalysisScreen.hpp"
#include "ui/WhatIfScreen.hpp"
#include <memory>
#include <algorithm>
namespace risktree::ui {
namespace {
// Unlike reflect(), retain the virtual document bounds rather than clipping
// them to the visible stencil during Render. Paging needs both dimensions.
class MeasureDocument final : public ftxui::Node {
public:
    MeasureDocument(ftxui::Element child,ftxui::Box& bounds)
        : Node(ftxui::Elements{std::move(child)}),bounds_(bounds) {}
    void ComputeRequirement() override {
        Node::ComputeRequirement();requirement_=children_[0]->requirement();
    }
    void SetBox(ftxui::Box box) override {
        bounds_=box;Node::SetBox(box);children_[0]->SetBox(box);
    }
private:
    ftxui::Box& bounds_;
};
}
ftxui::Element renderAppView(const AppController& controller,int width,int height,ContentViewport* viewport) {
    using namespace ftxui;
    if(width<64 || height<20) return vbox({text("RiskTree - terminal too small"),
        text("Resize to at least 64x20. q exits; h opens help.")})|border;
    const auto view=controller.view();Elements lines;
    lines.push_back(text(view.title)|bold|color(Color::Cyan));
    for(const auto& line:view.lines) lines.push_back(paragraph(line));
    lines.push_back(separator());lines.push_back(paragraph(view.feedback)|color(Color::Yellow));
    auto document=controller.screen()==AppScreen::Dashboard
        ? vbox({DashboardScreen(controller).render(width-32,viewport && viewport->byClass),separator(),paragraph(view.feedback)|color(Color::Yellow)})
        : vbox(std::move(lines));
    if(viewport) {
        document=std::make_shared<MeasureDocument>(document,viewport->contentBox)
            |focusPosition(0,viewport->position);
        return document|vscroll_indicator|yframe|flex|reflect(viewport->paneBox);
    }
    return document|vscroll_indicator|yframe|flex;
}
ftxui::Component makeAppComponent(AppController& controller,std::function<void()> onExit,std::function<ftxui::Dimensions()> dimensions) {
    using namespace ftxui;
    struct Fields { int selected=0,editorOpen=0;ContentViewport viewport;std::string holdings="data/sample_portfolio.csv",prices="data/sample_prices.csv"; };
    auto fields=std::make_shared<Fields>();fields->selected=static_cast<int>(controller.screen());
    auto holdingInput=Input(&fields->holdings,"Holdings CSV");
    auto priceInput=Input(&fields->prices,"Prices CSV");
    MenuOption option;option.on_change=[&,fields]{controller.selectScreen(fields->selected);fields->viewport.position=0;};
    auto menu=Menu(std::vector<std::string>{"Dashboard","Portfolio","Historical Analysis","What-if Simulator","Scenario Comparison","Help / Exit"},&fields->selected,option);
    auto load=Button("Load CSV",[&,fields]{controller.loadData(fields->holdings,fields->prices);fields->viewport.position=0;});
    auto demo=Button("Restore example",[&,fields]{controller.resetDemo();fields->viewport.position=0;});
    auto exit=Button("Exit",onExit);
    auto buttons=Container::Horizontal({load,demo,exit});
    auto layout=Container::Vertical({menu,holdingInput,priceInput,buttons});
    PortfolioScreen editor(controller);
    auto editorComponent=editor.component([fields,menu]{fields->editorOpen=0;fields->viewport.position=0;menu->TakeFocus();});
    HistoricalAnalysisScreen historical(controller);
    auto historicalComponent=historical.component([fields,menu]{fields->editorOpen=0;fields->viewport.position=0;menu->TakeFocus();},dimensions);
    WhatIfScreen whatIf(controller);
    auto whatIfComponent=whatIf.component([fields,menu]{fields->editorOpen=0;fields->viewport.position=0;menu->TakeFocus();},dimensions);
    auto pages=Container::Tab({layout,editorComponent,historicalComponent,whatIfComponent},&fields->editorOpen);
    auto renderer=Renderer(pages,[&,fields,menu,holdingInput,priceInput,buttons,dimensions,editorComponent,historicalComponent,whatIfComponent]{
        const auto terminalSize=dimensions();
        if(terminalSize.dimx<64 || terminalSize.dimy<20) return renderAppView(controller,terminalSize.dimx,terminalSize.dimy);
        if(fields->editorOpen==1) return editorComponent->Render();
        if(fields->editorOpen==2) return historicalComponent->Render();
        if(fields->editorOpen==3) return whatIfComponent->Render();
        auto actions=controller.screen()==AppScreen::Dashboard
            ? hbox({text(fields->viewport.byClass ? "[ Asset classes / a ]" : "[ Holdings / a ]")|reflect(fields->viewport.allocationButton),
                    text("  "),text("[ Open What-if / w ]")|reflect(fields->viewport.simulatorButton)})
            : text("");
        return vbox({text("RiskTree | What-if Portfolio Risk Analyzer")|bold|color(Color::Cyan),
            actions,separator(),hbox({menu->Render()|size(WIDTH,EQUAL,27),separator(),
                renderAppView(controller,terminalSize.dimx,terminalSize.dimy,&fields->viewport)})|flex,
            separator(),hbox({text("Holdings: "),holdingInput->Render()}),
            hbox({text("Prices:   "),priceInput->Render()}),buttons->Render(),
            text("PgUp/PgDn Home/End scroll | 1-6 screens | e edit | Tab focus | q exit")})|border|color(Color::RGB(29,53,76))|bgcolor(Color::RGB(245,242,231));
    });
    return CatchEvent(renderer,[&,fields,holdingInput,priceInput,menu,load,demo,exit,onExit,editor,editorComponent,historical,historicalComponent,whatIf,whatIfComponent](Event event) mutable {
        if(fields->editorOpen==3) {
            if(event==Event::Escape) {fields->editorOpen=0;fields->viewport.position=0;menu->TakeFocus();return true;}
            if(event==Event::Character('q') && !whatIf.typing()) {onExit();return true;}
            return false;
        }
        if(fields->editorOpen==2) {
            if(event==Event::Escape) {fields->editorOpen=0;fields->viewport.position=0;menu->TakeFocus();return true;}
            if(event==Event::Character('q') && !historical.typing()) {onExit();return true;}
            return false;
        }
        if(fields->editorOpen) {
            if(event==Event::Escape && !editor.pending()) {
                fields->editorOpen=0;fields->viewport.position=0;menu->TakeFocus();return true;
            }
            if(event==Event::Character('q') && !editor.typing() && !editor.pending()) {onExit();return true;}
            return false;
        }
        const bool typing=holdingInput->Focused() || priceInput->Focused();
        if(event==Event::Escape) { fields->selected=0;fields->viewport.position=0;controller.selectScreen(0);menu->TakeFocus();return true; }
        // FTXUI Menu uses Tab for menu entries by default. Reserve Tab here for
        // application-wide focus traversal so CSV inputs are always reachable.
        if(event==Event::Tab || event==Event::TabReverse) {
            const Components controls{menu,holdingInput,priceInput,load,demo,exit};
            std::size_t current=0;
            for(std::size_t i=0;i<controls.size();++i) if(controls[i]->Focused()) {current=i;break;}
            const auto next=event==Event::Tab ? (current+1)%controls.size()
                : (current+controls.size()-1)%controls.size();
            controls[next]->TakeFocus();return true;
        }
        const bool click=event.is_mouse() && event.mouse().button==Mouse::Left && event.mouse().motion==Mouse::Pressed;
        if(controller.screen()==AppScreen::Dashboard) {
            if((!typing && event==Event::Character('a')) || (click && fields->viewport.allocationButton.Contain(event.mouse().x,event.mouse().y))) {
                fields->viewport.byClass=!fields->viewport.byClass;
                fields->viewport.position=0;
                return true;
            }
            if((!typing && event==Event::Character('w')) || (click && fields->viewport.simulatorButton.Contain(event.mouse().x,event.mouse().y))) {
                whatIf.refresh(); fields->editorOpen=3; whatIfComponent->TakeFocus(); return true;
            }
        }
        if(event.is_mouse() && fields->viewport.paneBox.Contain(event.mouse().x,event.mouse().y)) {
            const auto button=event.mouse().button;
            if(button==Mouse::WheelUp || button==Mouse::WheelDown) {
                auto& v=fields->viewport;
                v.position=std::clamp(v.position+(button==Mouse::WheelUp ? -3 : 3),0,std::max(0,v.contentBox.y_max-v.contentBox.y_min));
                return true;
            }
        }
        if(typing) return false;
        if(event==Event::Character('e') && controller.screen()==AppScreen::WhatIf) {
            whatIf.refresh();fields->editorOpen=3;whatIfComponent->TakeFocus();return true;
        }
        if(event==Event::Character('e') && controller.screen()==AppScreen::Historical) {
            historical.refresh();fields->editorOpen=2;historicalComponent->TakeFocus();return true;
        }
        if(event==Event::Character('e') && controller.screen()==AppScreen::Portfolio) {
            editor.refresh();fields->editorOpen=1;editorComponent->TakeFocus();return true;
        }
        if(event==Event::PageUp || event==Event::PageDown || event==Event::Home || event==Event::End) {
            auto& viewport=fields->viewport;
            const int last=std::max(0,viewport.contentBox.y_max-viewport.contentBox.y_min);
            const int page=std::max(1,viewport.paneBox.y_max-viewport.paneBox.y_min);
            viewport.position=std::clamp(viewport.position,0,last);
            if(event==Event::Home) viewport.position=0;
            else if(event==Event::End) viewport.position=last;
            else if(event==Event::PageDown) viewport.position+=std::min(page,last-viewport.position);
            else viewport.position-=std::min(page,viewport.position);
            return true;
        }
        if(event==Event::Character('q') || event==Event::CtrlC) {onExit();return true;}
        if(event==Event::Character('h') || event==Event::Character('?')) {
            fields->selected=5;fields->viewport.position=0;controller.selectScreen(5);menu->TakeFocus();return true;
        }
        for(int i=0;i<6;++i) if(event==Event::Character(static_cast<char>('1'+i))) {
            fields->selected=i;fields->viewport.position=0;controller.selectScreen(i);menu->TakeFocus();return true;
        }
        return false;
    });
}
int runTerminal(AppController& controller) {
    auto app=ftxui::App::Fullscreen();app.TrackMouse(true);
    auto component=makeAppComponent(controller,app.ExitLoopClosure());app.Loop(component);return 0;
}
} // namespace risktree::ui
