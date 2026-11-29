#include "ui/PortfolioScreen.hpp"
#include "ui/AppTerminal.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <source_location>
#include <iterator>
#ifdef _WIN32
#include <windows.h>
#endif
namespace {
int checks=0;
void check(bool ok,std::source_location where=std::source_location::current()) {++checks;if(!ok) throw std::runtime_error("PortfolioScreen check "+std::to_string(checks)+" at line "+std::to_string(where.line()));}
}
void runPortfolioScreenTests() {
    using namespace risktree;using namespace risktree::ui;using namespace ftxui;
    AppController app;
    const std::vector<PriceSeries> prices{PriceSeries{"A",{{"2024-01-01",10},{"2024-01-02",12}}},
        PriceSeries{"B",{{"2024-01-01",20},{"2024-01-02",22}}}};
    check(app.replaceData(Portfolio{{{"A",1,8}}},prices));
    PortfolioScreen editor(app);
    check(editor.form().ticker=="A");
    editor.setForm({"B","2","18"});check(editor.stage(PortfolioAction::Add));
    check(app.state().portfolio.size()==1 && editor.pending());
    editor.cancel();check(!editor.pending() && app.state().portfolio.size()==1);
    check(editor.stage(PortfolioAction::Add));check(editor.confirm());
    check(app.state().portfolio.size()==2 && app.state().historical->endValue==56);
    check(app.state().comparison->rows.size()==3);
    editor.select(1);check(editor.form().ticker=="B" && editor.form().quantity=="2");
    editor.setForm({"B","3","18"});check(editor.stage(PortfolioAction::Change));
    editor.setForm({"B","999","18"}); // confirmation uses the staged snapshot
    check(editor.confirm());check(app.state().portfolio.at(1).quantity==3 && app.state().historical->endValue==78);
    check(app.state().scenarios[1].result.summary().before.totalValue==78);
    for(const auto& input:{PortfolioForm{"C","0","1"},{"C","-1","1"},{"C","nan","1"},
        {"C","1","inf"},{"C","1","-1"},{"C","1x","1"},{"","1","1"}}) {
        editor.setForm(input);check(!editor.stage(PortfolioAction::Add));check(!editor.pending());
        check(editor.feedback().find("Error:")!=std::string::npos);
    }
    editor.setForm({"A","1","1"});check(!editor.stage(PortfolioAction::Add));
    editor.refresh();editor.select(1);
    editor.setForm({"C","1","1"});check(editor.stage(PortfolioAction::Change));check(editor.confirm());
    check(app.state().portfolio.at(1).ticker=="C" && app.state().history[1].ticker()=="C");
    editor.setForm({"B","3","18"});check(editor.stage(PortfolioAction::Change));check(editor.confirm());
    check(app.state().portfolio.at(1).ticker=="B" && app.state().historical->endValue==78);
    editor.refresh();
    auto dir=std::filesystem::temp_directory_path()/"risktree-portfolio-screen-tests";
    for(unsigned i=0;std::filesystem::exists(dir);++i) dir=std::filesystem::temp_directory_path()/("risktree-portfolio-screen-tests-"+std::to_string(i));
    std::filesystem::create_directory(dir);
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code e;std::filesystem::remove_all(path,e);}} cleanup{dir};
    const auto holdings=dir/"holdings.csv",history=dir/"prices.csv";
    editor.setPaths(holdings.string(),history.string());check(editor.stage(PortfolioAction::Save));
    check(editor.feedback().find("overwritten")!=std::string::npos);const bool saved=editor.confirm();if(!saved) std::cerr<<editor.feedback()<<std::endl;check(saved);
    AppController restored;PortfolioScreen restoreScreen(restored);
    restoreScreen.setPaths(holdings.string(),history.string());check(restoreScreen.stage(PortfolioAction::Load));check(restoreScreen.confirm());
    check(restored.state().portfolio.at(1).quantity==3 && restored.state().portfolio.at(1).averageCost==18);
    check(restored.state().historical->endValue==78 && !restored.state().exampleData);
    check(!app.saveData(holdings,holdings));
    auto contentsOf=[](const std::filesystem::path& path){
        std::ifstream file(path,std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(file),{});
    };
    const auto beforeHoldings=contentsOf(holdings),beforePrices=contentsOf(history);
#ifndef _WIN32
    namespace fs=std::filesystem;
    const auto holdingsPermissions=fs::perms::owner_read|fs::perms::owner_write;
    const auto historyPermissions=holdingsPermissions|fs::perms::group_read;
    fs::permissions(holdings,holdingsPermissions,fs::perm_options::replace);
    fs::permissions(history,historyPermissions,fs::perm_options::replace);
    check(app.saveData(holdings,history));
    check(fs::status(holdings).permissions()==holdingsPermissions);
    check(fs::status(history).permissions()==historyPermissions);
#endif
    check(!app.saveData(holdings,dir));
    check(contentsOf(holdings)==beforeHoldings);
    AppController unsaved;
    check(unsaved.replaceData({}, {PriceSeries{"EMPTY"}}));
    check(!unsaved.saveData(holdings,history));
    check(contentsOf(holdings)==beforeHoldings && contentsOf(history)==beforePrices);
#ifdef _WIN32
    const auto locked=CreateFileW(history.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    check(locked!=INVALID_HANDLE_VALUE);
    AppController changed;
    const bool savedWhileLocked=changed.saveData(holdings,history);
    CloseHandle(locked);
    check(!savedWhileLocked);
    check(contentsOf(holdings)==beforeHoldings && contentsOf(history)==beforePrices);
#endif
    const auto real=dir/"real",alias=dir/"alias";
    std::filesystem::create_directory(real);
    std::error_code aliasError;
    std::filesystem::create_directory_symlink(real,alias,aliasError);
    auto checkAlias=[&](const std::filesystem::path& actual,const std::filesystem::path& link) {
        const auto first=actual/"new.csv",second=link/"new.csv";
        check(!std::filesystem::exists(first) && !std::filesystem::exists(second));
        const auto value=app.state().historical->endValue;
        check(!app.saveData(first,second));
        check(app.view().feedback.find("different files")!=std::string::npos);
        check(!std::filesystem::exists(first) && !std::filesystem::exists(second));
        check(app.state().historical->endValue==value);
        // Existing aliases must be rejected without truncating their contents.
        { std::ofstream out(actual/"existing.csv");out<<"sentinel"; }
        check(!app.saveData(actual/"existing.csv",link/"existing.csv"));
        std::ifstream in(actual/"existing.csv");std::string contents;in>>contents;
        check(contents=="sentinel");
        // Distinct filenames under the same directory alias remain valid.
        check(app.saveData(actual/"positions.csv",link/"prices.csv"));
        AppController reloaded;
        check(reloaded.loadData(actual/"positions.csv",link/"prices.csv"));
        check(reloaded.state().historical->endValue==value);
    };
    if(!aliasError) checkAlias(real,alias);
    else {
        // Windows without symlink permission can run this regression using a
        // pre-created junction under the ignored build directory.
        auto fixture=std::filesystem::path{"build/csv-alias-fixture"};
        if(!std::filesystem::exists(fixture)) fixture="csv-alias-fixture";
        if(std::filesystem::exists(fixture/"alias")) checkAlias(fixture/"real",fixture/"alias");
        else std::cout<<"SKIP directory alias regression: "<<aliasError.message()<<'\n';
    }
    editor.setPaths("",history.string());check(!editor.stage(PortfolioAction::Save));
    editor.setPaths((dir/"missing.csv").string(),history.string());check(editor.stage(PortfolioAction::Load));check(!editor.confirm());
    check(app.state().historical->endValue==78);
    editor.select(0);check(editor.stage(PortfolioAction::Delete));check(editor.confirm());
    check(app.state().portfolio.size()==1 && app.state().historical->endValue==66);
    check(editor.stage(PortfolioAction::Delete));check(editor.confirm());
    check(app.state().portfolio.empty() && !app.state().historical && app.state().scenarios.empty());
    check(!editor.stage(PortfolioAction::Delete));
    editor.setForm({"A","1","8"});check(editor.stage(PortfolioAction::Add));check(editor.confirm());
    check(app.state().historical->endValue==12);
    AppController personal;
    check(personal.replaceData({},{}));
    check(personal.addPosition({"PERSONAL",2,5},PricePoint{"2025-01-02",7}));
    check(personal.editPrice("PERSONAL","2025-01-01",6));
    check(personal.editPrice("PERSONAL","2025-01-02",8));
    check(personal.state().historical->endValue==16 && personal.state().valueCurve.size()==2);
    check(personal.editPrice("PERSONAL","2025-01-02",{}));
    const auto revision=personal.state().revision;
    check(!personal.editPrice("PERSONAL","2025-01-01",{}));
    check(!personal.editPrice("PERSONAL","2025-02-30",4));
    check(personal.state().revision==revision && personal.state().historical->endValue==12);
    bool back=false;auto component=editor.component([&]{back=true;});component->TakeFocus();
    editor.setForm({"A","2","8"});check(editor.stage(PortfolioAction::Change));
    check(component->OnEvent(Event::Escape) && !editor.pending());check(app.state().portfolio.at(0).quantity==1);
    check(editor.stage(PortfolioAction::Change));check(component->OnEvent(Event::Return));check(app.state().portfolio.at(0).quantity==2);
    component->OnEvent(Event::Tab);check(editor.typing());
    component->OnEvent(Event::Character('q'));check(!back);
    auto canvas=Screen::Create(Dimension::Fixed(80),Dimension::Fixed(20));Render(canvas,component->Render());
    check(canvas.ToString().find("Portfolio editor")!=std::string::npos && canvas.ToString().find("Manage files")!=std::string::npos);
    app.selectScreen(1);auto root=makeAppComponent(app,[]{},[]{return Dimensions{80,20};});root->TakeFocus();
    auto modal=Screen::Create(Dimension::Fixed(80),Dimension::Fixed(20));Render(modal,root->Render());
    check(modal.ToString().find("Portfolio editor")!=std::string::npos);
    check(root->OnEvent(Event::Escape));check(app.screen()==AppScreen::Dashboard);
    // Exercise the complete import route through the same controls used by a terminal mouse.
    for(const int width:{64,100}) {
        AppController imported;
        imported.selectScreen(0);
        auto ui=makeAppComponent(imported,[]{},[=]{return Dimensions{width,20};});
        ui->TakeFocus();
        auto clickLabel=[&](std::string label) {
            auto frame=Screen::Create(Dimension::Fixed(width),Dimension::Fixed(20));
            Render(frame,ui->Render());
            for(int y=0;y<20;++y)for(int x=0;x+static_cast<int>(label.size())<=width;++x) {
                std::size_t i=0;
                while(i<label.size() && frame.CellAt(x+static_cast<int>(i),y).character==label.substr(i,1))++i;
                if(i!=label.size())continue;
                Mouse mouse;mouse.x=x;mouse.y=y;mouse.button=Mouse::Left;mouse.motion=Mouse::Pressed;
                ui->OnEvent(Event::Mouse("",mouse));mouse.motion=Mouse::Released;
                ui->OnEvent(Event::Mouse("",mouse));return;
            }
            throw std::runtime_error("Missing import control "+label+" at width "+std::to_string(width));
        };
        auto contents=[&]{
            auto frame=Screen::Create(Dimension::Fixed(width),Dimension::Fixed(20));
            Render(frame,ui->Render());return frame.ToString();
        };
        check(contents().find("[ Holdings / A ]")!=std::string::npos);
        check(ui->OnEvent(Event::Character('A')));
        check(contents().find("[ Asset classes / A ]")!=std::string::npos);
        clickLabel("[ What-if / W ]");check(imported.screen()==AppScreen::WhatIf);
        check(ui->OnEvent(Event::Escape));
        clickLabel("Edit holdings");clickLabel("Add");
        check(contents().find("New asset")!=std::string::npos);
        clickLabel("Confirm addition");
        check(contents().find("Error:")!=std::string::npos);
        clickLabel("Cancel addition");
        check(imported.state().portfolio.size()==3);
        clickLabel("Add");
        for(char c:std::string("NEW_ASSET"))ui->OnEvent(Event::Character(c));
        ui->OnEvent(Event::Tab);ui->OnEvent(Event::Tab);
        ui->OnEvent(Event::Character('5'));
        ui->OnEvent(Event::Tab);ui->OnEvent(Event::Tab);ui->OnEvent(Event::Tab);
        ui->OnEvent(Event::Character('7'));
        clickLabel("Confirm addition");clickLabel("Confirm change");
        check(imported.state().portfolio.find("NEW_ASSET").has_value());
        check(imported.removePosition("NEW_ASSET"));
        clickLabel("Add");
        for(char c:std::string("NEW_ASSET"))ui->OnEvent(Event::Character(c));
        check(contents().find("Use existing price history")!=std::string::npos);
        ui->OnEvent(Event::Tab);ui->OnEvent(Event::Tab);
        ui->OnEvent(Event::Character('5'));
        clickLabel("Confirm addition");clickLabel("Confirm change");
        check(imported.state().portfolio.find("NEW_ASSET").has_value());
        check(imported.state().history.back().size()==1 && imported.state().history.back().at(0).close==7);
        check(imported.removePosition("NEW_ASSET"));
        check(ui->OnEvent(Event::Escape));
        clickLabel("CSV / Excel");clickLabel("data/...");
        const std::string path=width==64 ? "tests/broker.csv" : "data/example_broker.xlsx";
        for(char c:path)ui->OnEvent(Event::Character(c));
        clickLabel("Open file");clickLabel("Preview");
        check(imported.state().exampleData);
        clickLabel("Confirm import");
        check(!imported.state().exampleData && imported.state().historical->endValue==140540);
        clickLabel("Import table");
        if(width==64) {
            clickLabel(path);
            ui->OnEvent(Event::End);
            for(std::size_t i=0;i<path.size();++i)ui->OnEvent(Event::Backspace);
            for(char c:std::string("data/example_broker.xlsx"))ui->OnEvent(Event::Character(c));
            clickLabel("Open file");
        }
        clickLabel("Next sheet");clickLabel("Switch type");
        clickLabel("Preview");clickLabel("Confirm import");
        check(imported.state().historical->endDate=="2026-03-02" && imported.state().historical->endValue==142546);
        // Edit the imported close in the holding form, dismiss once, then commit by mouse.
        clickLabel("71000");ui->OnEvent(Event::End);
        for(int i=0;i<5;++i)ui->OnEvent(Event::Backspace);
        for(char c:std::string("72000"))ui->OnEvent(Event::Character(c));
        clickLabel("Edit");clickLabel("Cancel change");
        check(imported.state().historical->endValue==142546);
        clickLabel("Edit");clickLabel("Confirm change");
        check(imported.state().historical->endValue==144546);
        const auto revision=imported.state().revision;
        check(!imported.updatePosition("005930",{"005930",9,100},PricePoint{"2026-02-30",55}));
        check(imported.state().revision==revision && imported.state().historical->endValue==144546);

        const auto pickerRoot=dir/std::to_string(width)/std::filesystem::path(u8"개인 장부");
        const auto child=pickerRoot/"ZZ-folder";
        std::filesystem::create_directories(child);
        std::filesystem::create_directory(pickerRoot/"AA-empty");
        const auto name=width==64 ? "positions.csv" : "positions.xlsx";
        std::filesystem::copy_file(path,child/name);
        std::ofstream(pickerRoot/"00.csv")<<"ticker,close";
        struct RestoreDirectory {
            std::filesystem::path original;
            ~RestoreDirectory(){std::filesystem::current_path(original);}
        } restoreDirectory{std::filesystem::current_path()};
        std::filesystem::current_path(pickerRoot);
        clickLabel("Import table");clickLabel("Browse");
        const auto listing=contents();
        check(listing.find("AA-empty/")<listing.find("ZZ-folder/") && listing.find("ZZ-folder/")<listing.find("00.csv"));
        clickLabel("AA-empty/");clickLabel("Up one folder");
        clickLabel("ZZ-folder/");check(ui->OnEvent(Event::Special("\x1b[1;3A")));
        check(ui->OnEvent(Event::Return)); // the previous folder is still selected
        clickLabel(name);clickLabel("Preview");
        check(imported.state().revision==revision);
        clickLabel("Back");check(imported.state().revision==revision);
        clickLabel("Import table");clickLabel("Browse");
        for(auto folder=child;folder!=folder.parent_path();folder=folder.parent_path())
            check(ui->OnEvent(Event::Special("\x1b[1;3A")));
        const auto atRoot=contents();
        clickLabel("Up one folder");
        check(contents()==atRoot);
        clickLabel("Back");clickLabel("Back");clickLabel("Manage files");
        auto replaceFilename=[&](const std::string& oldName,const std::string& newName){
            clickLabel(oldName);ui->OnEvent(Event::End);
            for(std::size_t i=0;i<oldName.size();++i)ui->OnEvent(Event::Backspace);
            for(char c:newName)ui->OnEvent(Event::Character(c));
        };
        replaceFilename("portfolio.csv","my-book.csv");
        replaceFilename("prices.csv","my-history.csv");
        clickLabel("Save CSV");clickLabel("Confirm change");
        check(std::filesystem::exists("my-book.csv") && std::filesystem::exists("my-history.csv"));
        clickLabel("Restore example");clickLabel("Confirm change");
        check(imported.state().exampleData);
        clickLabel("Manage files");
        replaceFilename("my-book.csv","other-book.csv");
        replaceFilename("my-history.csv","other-history.csv");
        clickLabel("Browse holdings");clickLabel("my-book.csv");
        clickLabel("Browse prices");clickLabel("my-history.csv");
        clickLabel("Load CSV");clickLabel("Confirm change");
        check(!imported.state().exampleData && imported.state().historical->endValue==144546);
        clickLabel("Import CSV / Excel");check(contents().find("Import table")!=std::string::npos);
    }
    {
        AppController renamed;
        check(renamed.replaceData(Portfolio{{{"A",1,10},{"B",1,80}}},
            {PriceSeries{"A",{{"2026-01-01",10}}},PriceSeries{"B",{{"2026-01-01",80}}}}));
        check(renamed.removePosition("B"));
        PortfolioScreen change(renamed);
        auto draft=change.form();draft.ticker="B";draft.close="10.00";change.setForm(draft);
        check(change.stage(PortfolioAction::Change) && change.confirm());
        check(renamed.state().currentValuation->positions.front().currentPrice==80);
        draft=change.form();draft.close="75";change.setForm(draft);
        check(change.stage(PortfolioAction::Change));
        check(change.feedback().find("80 -> 75")!=std::string::npos);
        check(change.confirm() && renamed.state().currentValuation->positions.front().currentPrice==75);
    }
    std::cout<<"PortfolioScreen: "<<checks<<" checks passed.\n";
}
