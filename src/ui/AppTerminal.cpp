#include "ui/AppTerminal.hpp"
#include <memory>
namespace risktree::ui {
ftxui::Element renderAppView(const AppController& controller,int width,int height) {
    using namespace ftxui;
    if(width<64 || height<20) return vbox({text("RiskTree - terminal too small"),
        text("Resize to at least 64x20. q exits; h opens help.")})|border;
    const auto view=controller.view();Elements lines;
    lines.push_back(text(view.title)|bold|color(Color::Cyan));
    for(const auto& line:view.lines) lines.push_back(paragraph(line));
    lines.push_back(separator());lines.push_back(paragraph(view.feedback)|color(Color::Yellow));
    return vbox(std::move(lines))|vscroll_indicator|frame|flex;
}
ftxui::Component makeAppComponent(AppController& controller,std::function<void()> onExit) {
    using namespace ftxui;
    struct Fields { int selected=0;std::string holdings="data/sample_portfolio.csv",prices="data/sample_prices.csv"; };
    auto fields=std::make_shared<Fields>();fields->selected=static_cast<int>(controller.screen());
    auto holdingInput=Input(&fields->holdings,"Holdings CSV");
    auto priceInput=Input(&fields->prices,"Prices CSV");
    MenuOption option;option.on_change=[&,fields]{controller.selectScreen(fields->selected);};
    auto menu=Menu(std::vector<std::string>{"Dashboard","Portfolio","Historical Analysis","What-if Simulator","Scenario Comparison","Data Structure Benchmark","Help / Exit"},&fields->selected,option);
    auto load=Button("Load CSV",[&,fields]{controller.loadData(fields->holdings,fields->prices);});
    auto demo=Button("Restore example",[&]{controller.resetDemo();});
    auto exit=Button("Exit",onExit);
    auto buttons=Container::Horizontal({load,demo,exit});
    auto layout=Container::Vertical({menu,holdingInput,priceInput,buttons});
    auto renderer=Renderer(layout,[&,fields,menu,holdingInput,priceInput,buttons]{
        const auto dimensions=Terminal::Size();
        if(dimensions.dimx<64 || dimensions.dimy<20) return renderAppView(controller,dimensions.dimx,dimensions.dimy);
        return vbox({text("RiskTree | What-if Portfolio Risk Analyzer")|bold|color(Color::Cyan),
            separator(),hbox({menu->Render()|size(WIDTH,EQUAL,27),separator(),
                renderAppView(controller,dimensions.dimx,dimensions.dimy)})|flex,
            separator(),hbox({text("Holdings: "),holdingInput->Render()}),
            hbox({text("Prices:   "),priceInput->Render()}),buttons->Render(),
            text("1-7 screens | Tab focus | arrows menu | h help | Esc home | q exit")})|border;
    });
    return CatchEvent(renderer,[&,fields,holdingInput,priceInput,menu,load,demo,exit,onExit](Event event){
        const bool typing=holdingInput->Focused() || priceInput->Focused();
        if(event==Event::Escape) { fields->selected=0;controller.selectScreen(0);menu->TakeFocus();return true; }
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
        if(typing) return false;
        if(event==Event::Character('q') || event==Event::CtrlC) {onExit();return true;}
        if(event==Event::Character('h') || event==Event::Character('?')) {
            fields->selected=6;controller.selectScreen(6);menu->TakeFocus();return true;
        }
        for(int i=0;i<7;++i) if(event==Event::Character(static_cast<char>('1'+i))) {
            fields->selected=i;controller.selectScreen(i);menu->TakeFocus();return true;
        }
        return false;
    });
}
int runTerminal(AppController& controller) {
    auto app=ftxui::App::Fullscreen();app.TrackMouse(false);
    auto component=makeAppComponent(controller,app.ExitLoopClosure());app.Loop(component);return 0;
}
} // namespace risktree::ui
