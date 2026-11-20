#include "ui/TranslatedMenu.hpp"
#include "ui/Charts.hpp"
#include "ui/ScenarioComparisonScreen.hpp"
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
    if(width<64 || height<20) return vbox({text(tr("RiskTree - terminal too small")),
        text(tr("Resize to at least 64x20. q exits; h opens help."))})|border;
    const auto view=controller.view();Elements lines;
    lines.push_back(text(view.title)|bold|color(theme::history));
    for(const auto& line:view.lines) lines.push_back(paragraph(line));
    lines.push_back(separator());lines.push_back(paragraph(view.feedback)|color(theme::warning));
    auto document=controller.screen()==AppScreen::Dashboard
        ? vbox({DashboardScreen(controller).render(width-4,viewport && viewport->byClass),separator(),paragraph(view.feedback)|color(theme::warning)})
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
    struct Fields {
        int selected=0,page=0;
        std::size_t scenarioRevision=0;
        ContentViewport viewport;
        std::weak_ptr<ComponentBase> navigation;
    };
    auto fields=std::make_shared<Fields>();
    fields->selected=static_cast<int>(controller.screen());
    auto toggleLanguage=[fields]{
        setLanguage(language()==Language::Korean ? Language::English : Language::Korean);
        fields->viewport.position=0;
    };
    auto switchLanguage=Button("한국어 / English",toggleLanguage,ButtonOption::Ascii());
    auto exit=Button(&tr("Exit"),onExit,ButtonOption::Ascii());
    auto languageControl=Maybe(switchLanguage,[fields]{return fields->selected==5;});
    auto general=Container::Vertical({languageControl,exit});
    PortfolioScreen editor(controller);
    HistoricalAnalysisScreen historical(controller);
    WhatIfScreen whatIf(controller);
    fields->scenarioRevision=controller.state().revision;
    auto back=[&controller,fields]{
        controller.selectScreen(0);
        fields->selected=0;
        fields->page=0;
        fields->viewport.position=0;
        if(auto menu=fields->navigation.lock()) menu->TakeFocus();
    };
    auto paneDimensions=[dimensions]{auto d=dimensions();--d.dimy;return d;};
    auto portfolioPane=editor.component(back);
    auto historyPane=historical.component(back,paneDimensions);
    auto scenarioPane=whatIf.component(back,paneDimensions);
    ScenarioComparisonScreen comparison(controller);
    auto comparisonPane=comparison.component(paneDimensions);
    auto pages=Container::Tab({general,portfolioPane,historyPane,scenarioPane,comparisonPane},&fields->page);
    auto select=[&,fields,editor,historical,whatIf,comparison](int index) mutable {
        if(index!=3) whatIf.endDrag();
        controller.selectScreen(index);
        fields->selected=index;
        fields->page=index>=1 && index<=4 ? index : 0;
        fields->viewport.position=0;
        if(index==1) editor.refresh();
        if(index==2) historical.refresh();
        if(index==4) comparison.refresh(whatIf.latestCustom());
        if(index==3 && fields->scenarioRevision!=controller.state().revision) {
            whatIf.refresh();
            fields->scenarioRevision=controller.state().revision;
        }
    };
    MenuOption option=MenuOption::Horizontal();
    option.entries_option.animated_colors={};
    option.entries_option.transform=[](const EntryState& e) {
        auto label=text(" "+e.label+" ");
        return label|color(e.active ? theme::card : theme::ink)|bgcolor(e.active ? theme::ink : theme::paper);
    };
    option.on_change=[fields,select]() mutable {select(fields->selected);};
    auto menu=Menu(menuLabels({"1 Home","2 Portfolio","3 History","4 What-if","5 Compare","6 Settings"}),&fields->selected,option);
    fields->navigation=menu;
    select(fields->selected);
    auto layout=Container::Vertical({menu,pages});
    auto renderer=Renderer(layout,[&,fields,menu,pages,exit,languageControl,dimensions]{
        const auto d=dimensions();
        if(d.dimx<64 || d.dimy<20) return renderAppView(controller,d.dimx,d.dimy);
        Element body;
        if(fields->page) body=pages->Render();
        else {
            auto actions=text("");
            if(controller.screen()==AppScreen::Dashboard) {
                auto files=hbox({text(tr(" Edit holdings "))|bold|color(theme::card)|bgcolor(theme::history)|reflect(fields->viewport.editButton),
                    text(" "),text(tr(" CSV / Excel "))|bold|color(theme::history)|bgcolor(theme::grid)|reflect(fields->viewport.importButton)});
                auto shortcuts=hbox({text(fields->viewport.byClass ? tr("[ Asset classes / A ]") : tr("[ Holdings / A ]"))|reflect(fields->viewport.allocationButton),
                    text(" "),text(tr("[ What-if / W ]"))|reflect(fields->viewport.simulatorButton)});
                actions=d.dimx<80 ? vbox({files,shortcuts}) : hbox({files,filler(),shortcuts});
            }
            if(controller.screen()==AppScreen::Help) {
                actions=hbox({text(tr("Language")+" (L): "),languageControl->Render(),text(language()==Language::Korean ? "  현재: 한국어" : "  Current: English")});
            }
            body=vbox({actions,renderAppView(controller,d.dimx,d.dimy,&fields->viewport)|flex,
                hbox({text(tr("1-6 screens | Tab focus | PgUp/PgDn scroll | q exit"))|flex,exit->Render()})})|border;
        }
        auto brand=d.dimx>=90 ? text(" RISKTREE  ")|bold|color(theme::card)|bgcolor(theme::ink) : text("");
        return vbox({hbox({brand,menu->Render()|xframe|flex}),body|flex})|color(theme::ink)|bgcolor(theme::paper);
    });
    return CatchEvent(renderer,[&,fields,select,menu,pages,exit,switchLanguage,toggleLanguage,onExit,editor,historical,whatIf,portfolioPane](Event event) mutable {
        if(fields->page==1 && editor.pending())return portfolioPane->OnEvent(event);
        const bool typing=fields->page==1 ? editor.typing() : fields->page==2 ? historical.typing() :
            fields->page==3 && whatIf.typing();
        if(typing && event==Event::Return) {
            pages->OnEvent(event);
            menu->TakeFocus();
            return true;
        }
        if(event==Event::Escape && fields->page==3 && whatIf.cancelHistoricalDrag())return true;
        if(event==Event::Escape) {select(0);menu->TakeFocus();return true;}
        if(!typing) {
            for(int i=0;i<6;++i) if(event==Event::Character(static_cast<char>('1'+i))) {
                select(i);menu->TakeFocus();return true;
            }
            if(controller.screen()==AppScreen::Help && (event==Event::Character('l') || event==Event::Character('L'))) {
                toggleLanguage();return true;
            }
            if(event==Event::Character('h') || event==Event::Character('?')) {select(5);menu->TakeFocus();return true;}
            if(event==Event::Character('q') || event==Event::CtrlC) {onExit();return true;}
        }
        if(fields->page) {
            if(menu->Focused() && (event==Event::Tab || event==Event::Return)) {pages->TakeFocus();return true;}
            return false;
        }
        if(event==Event::Tab || event==Event::TabReverse) {
            Components controls{menu,exit};
            if(controller.screen()==AppScreen::Help) controls.push_back(switchLanguage);
            std::size_t current=0;
            for(std::size_t i=0;i<controls.size();++i) if(controls[i]->Focused()) {current=i;break;}
            const auto next=event==Event::Tab ? (current+1)%controls.size() : (current+controls.size()-1)%controls.size();
            controls[next]->TakeFocus();return true;
        }
        const bool click=event.is_mouse() && event.mouse().button==Mouse::Left && event.mouse().motion==Mouse::Pressed;
        if(controller.screen()==AppScreen::Dashboard) {
            const bool edit=event==Event::Character('e') || (click && fields->viewport.editButton.Contain(event.mouse().x,event.mouse().y));
            const bool import=event==Event::Character('i') || (click && fields->viewport.importButton.Contain(event.mouse().x,event.mouse().y));
            if(edit || import) {
                select(1);
                if(import)editor.openImport();
                pages->TakeFocus();
                return true;
            }
            if((!typing && (event==Event::Character('a') || event==Event::Character('A'))) || (click && fields->viewport.allocationButton.Contain(event.mouse().x,event.mouse().y))) {
                fields->viewport.byClass=!fields->viewport.byClass;
                fields->viewport.position=0;return true;
            }
            if((!typing && (event==Event::Character('w') || event==Event::Character('W'))) || (click && fields->viewport.simulatorButton.Contain(event.mouse().x,event.mouse().y))) {
                select(3);menu->TakeFocus();return true;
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
        return false;
    });
}
int runTerminal(AppController& controller) {
    auto app=ftxui::App::Fullscreen();app.TrackMouse(true);
    auto component=makeAppComponent(controller,app.ExitLoopClosure());app.Loop(component);return 0;
}
} // namespace risktree::ui
