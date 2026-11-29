#include "ui/ImportScreen.hpp"
#include "ui/Charts.hpp"
#include "TableImport.hpp"
#include "Language.hpp"
#include <algorithm>
#include <charconv>

namespace risktree::ui {
namespace {
struct PickerState {
    std::string status;
    bool allowWorkbook=false;
    // Paths stay native until they are displayed in the UTF-8 terminal.
    int selectedFile=0;
    bool listRendered=false;
    std::filesystem::path directory;
    std::vector<std::filesystem::path> paths;
    std::vector<std::string> filenames;
    static std::string displayPath(const std::filesystem::path& path) {
        auto u8=path.u8string();
        return {u8.begin(),u8.end()};
    }
    bool hasParent() const {
        return !directory.empty() && directory!=directory.parent_path();
    }
    void listFiles(std::filesystem::path target, std::filesystem::path previous={}) {
        std::vector<std::filesystem::path> folders,files;
        for(const auto& entry:std::filesystem::directory_iterator(target)) {
            std::error_code error;
            if(entry.is_directory(error)) {folders.push_back(entry.path());continue;}
            if(!entry.is_regular_file(error))continue;
            auto ext=displayPath(entry.path().extension());
            for(auto& c:ext)if(c>='A' && c<='Z')c+=32;
            if(ext==".csv" || (allowWorkbook && ext==".xlsx"))files.push_back(entry.path());
        }
        std::sort(folders.begin(),folders.end());
        std::sort(files.begin(),files.end());
        const auto folderCount=folders.size();
        folders.insert(folders.end(),files.begin(),files.end());
        std::vector<std::string> names;
        int selection=0;
        for(std::size_t i=0;i<folders.size();++i) {
            names.push_back(displayPath(folders[i].filename())+(i<folderCount ? "/" : ""));
            if(folders[i]==previous)selection=static_cast<int>(i);
        }
        directory=std::move(target);
        paths=std::move(folders);
        filenames=std::move(names);
        selectedFile=selection;
        listRendered=false;
        status.clear();
    }
};
struct ImportForm {
    int pane=0;
    std::string path, date, headerText="1", close, status;
    std::vector<ImportTable> tables;
    std::size_t sheet=0,header=0,row=0,revision=0;
    ColumnMap columns{};
    std::vector<std::string> overrides;
    std::optional<ImportedData> preview;
    ImportKind kind=ImportKind::Holdings;
    const ImportTable& table() const {return tables.at(sheet);}
    void invalidate() {preview.reset();status.clear();}
    void selectRow(std::size_t index) {
        row=std::min(index,table().rows.size()-1);
        close=overrides[row];
    }
    void selectHeader() {
        invalidate();
        std::size_t index=0;
        auto [ptr,ec]=std::from_chars(headerText.data(),headerText.data()+headerText.size(),index);
        if(ec!=std::errc{} || ptr!=headerText.data()+headerText.size() || !index || index>table().rows.size())
            throw std::invalid_argument(tr("Select header row"));
        header=index-1;
        columns=matchHeaders(table().rows[header]);selectRow(header+1);
    }
    void selectSheet() {
        headerText="1";overrides.assign(table().rows.size(),"");selectHeader();
    }
};

// Menu owns per-entry hit boxes. Only use them after the current folder has
// rendered and for mouse events within the visible, scrolled list.
class FileList final : public ftxui::ComponentBase {
public:
    FileList(std::shared_ptr<PickerState> form,std::function<void()> open)
        : form_(std::move(form)),open_(std::move(open)) {
        ftxui::MenuOption option;
        option.on_enter=open_;
        menu_=ftxui::Menu(&form_->filenames,&form_->selectedFile,option);
        Add(menu_);
    }
    ftxui::Element OnRender() override {
        auto rows=menu_->Render();
        form_->listRendered=true;
        return rows|ftxui::vscroll_indicator|ftxui::yframe|ftxui::flex|ftxui::reflect(bounds_);
    }
    bool OnEvent(ftxui::Event event) override {
        if(!event.is_mouse())return menu_->OnEvent(event);
        const auto mouse=event.mouse();
        if(!form_->listRendered || !bounds_.Contain(mouse.x,mouse.y))return false;
        if(!menu_->OnEvent(event))return false;
        if(mouse.button==ftxui::Mouse::Left && mouse.motion==ftxui::Mouse::Pressed)open_();
        return true;
    }
private:
    std::shared_ptr<PickerState> form_;
    std::function<void()> open_;
    ftxui::Component menu_;
    ftxui::Box bounds_;
};
}
FilePicker filePicker(bool allowWorkbook,std::function<void(std::string)> onSelect,std::function<void()> back) {
    using namespace ftxui;
    auto s=std::make_shared<PickerState>();
    s->allowWorkbook=allowWorkbook;
    auto choose=[s,onSelect] {
        try {
            if(s->paths.empty())return;
            const auto path=s->paths.at(s->selectedFile);
            if(std::filesystem::is_directory(path))s->listFiles(path);
            else onSelect(PickerState::displayPath(path));
        } catch(const std::exception& e){s->status=localizedStatus(e.what());}
    };
    auto list=std::make_shared<FileList>(s,choose);
    auto goUp=[s,list] {
        if(!s->hasParent())return;
        try {
            s->listFiles(s->directory.parent_path(),s->directory);
            list->TakeFocus();
        } catch(const std::exception& e){s->status=localizedStatus(e.what());}
    };
    auto up=Maybe(Button(&tr("Up one folder"),goUp,actionStyle()),[s]{return s->hasParent();});
    auto select=Button(&tr("Open file"),choose,actionStyle());
    auto done=Button(&tr("Back"),std::move(back),actionStyle());
    auto fileActions=Container::Horizontal({select,done});
    auto controls=Container::Vertical({list,up,fileActions});
    auto picker=Renderer(controls,[=]{
        auto parent=s->hasParent() ? up->Render() : text(tr("Up one folder"))|dim;
        return vbox({hbox({parent,text("  "),text(PickerState::displayPath(s->directory))|bold|focusPositionRelative(1,0)|xframe|xflex}),
            list->Render(),
            fileActions->Render(),paragraph(s->status)})|border;
    });
    picker=CatchEvent(picker,[goUp](Event e){
        if(e!=Event::Special("\x1b[1;3A"))return false;
        goUp();return true;
    });
    return {picker,[s] {
        try {s->listFiles(s->directory.empty() ? std::filesystem::current_path() : s->directory);}
        catch(const std::exception& e){s->status=localizedStatus(e.what());}
    }};
}
ftxui::Component importScreen(AppController& app,std::function<void()> back,
    std::vector<std::weak_ptr<ftxui::ComponentBase>>& inputs) {
    using namespace ftxui;
    auto s=std::make_shared<ImportForm>();
    auto button=[s](std::string& label, std::function<void()> fn) {
        return Button(&label,[s,fn]{try {fn();} catch(const std::exception& e){s->preview.reset();s->status=localizedStatus(e.what());}},actionStyle());
    };
    InputOption single;single.multiline=false;
    auto input=[&](std::string& value,const char* hint,std::function<void()> change) {
        auto opt=single;opt.on_change=change;
        auto field=Input(&value,hint,opt);inputs.push_back(field);return field;
    };
    auto path=input(s->path,"data/...",[s]{s->invalidate();s->tables.clear();});
    auto openFile=[s,&app] {
        s->tables.clear();s->invalidate();s->sheet=0;s->tables=openTables(std::filesystem::path(std::u8string(s->path.begin(),s->path.end())));s->selectSheet();
        if(s->date.empty() && app.state().historical) s->date=app.state().historical->endDate;
    };
    auto open=button(tr("Open file"),openFile);
    auto picker=filePicker(true,[s,openFile](std::string selected){
        s->path=std::move(selected);s->pane=0;
        try {openFile();} catch(const std::exception& e){s->status=localizedStatus(e.what());}
    },[s]{s->pane=0;});
    auto browseFiles=button(tr("Browse"),[s,refresh=picker.refresh]{refresh();s->pane=1;});
    auto sheetButton=button(tr("Next sheet"),[s]{if(!s->tables.empty()){s->sheet=(s->sheet+1)%s->tables.size();s->selectSheet();}});
    auto nextSheet=Maybe(sheetButton,[s]{return s->tables.size()>1;});
    auto mode=button(tr("Switch type"),[s]{s->invalidate();s->kind=s->kind==ImportKind::Holdings ? ImportKind::History : ImportKind::Holdings;});
    auto date=input(s->date,"YYYY-MM-DD",[s]{s->invalidate();});
    auto header=input(s->headerText,"1",[s]{s->invalidate();if(!s->tables.empty())try{s->selectHeader();}catch(const std::exception& e){s->status=e.what();}});
    static const char* keys[]={"Ticker","Quantity","Average cost","Close","Asset class","Date"};
    Components mappings;
    for(std::size_t i=0;i<fieldCount;++i) mappings.push_back(button(tr(keys[i]),[s,i]{
        if(s->tables.empty())return;
        s->invalidate();auto& col=s->columns[i];
        if(++col>=static_cast<int>(s->table().rows[s->header].size())) col=-1;
    }));
    auto previous=button(tr("Previous row"),[s]{if(!s->tables.empty() && s->row>s->header+1)s->selectRow(s->row-1);});
    auto next=button(tr("Next row"),[s]{if(!s->tables.empty())s->selectRow(s->row+1);});
    auto close=input(s->close,"...",[s]{s->invalidate();if(!s->tables.empty())s->overrides.at(s->row)=s->close;});
    auto preview=button(tr("Preview"),[s,&app]{
        s->invalidate();
        if(s->tables.empty())throw std::invalid_argument(tr("Open file"));
        if(std::to_string(s->header+1)!=s->headerText)throw std::invalid_argument(tr("Select header row"));
        s->preview=previewTable(s->table(),s->header,s->columns,s->kind,s->date,app.state().portfolio,app.state().history,s->overrides);
        s->revision=app.state().revision;
        const auto values=s->preview->portfolio.valueSeries(s->preview->history);
        s->status=tr("Holdings")+": "+std::to_string(s->preview->portfolio.size())+"   "+tr("Price history")+": "+std::to_string(s->preview->history.size());
        if(!values.empty())s->status+="   "+values.back().date+"   "+displayNumber(values.back().close);
    });
    auto apply=button(tr("Confirm import"),[s,&app,back]{
        if(!s->preview || s->revision!=app.state().revision)throw std::invalid_argument(tr("Preview first"));
        const bool synthetic=s->kind==ImportKind::History && app.state().exampleData;
        if(!app.replaceData(s->preview->portfolio,s->preview->history,synthetic))
            throw std::runtime_error(app.view().feedback);
        s->invalidate();back();
    });
    auto cancel=button(tr("Back"),[s,back]{s->invalidate();back();});
    auto fileLine=Container::Horizontal({path,browseFiles,open,nextSheet});
    auto metadata=Container::Horizontal({mode,header,date});
    auto mapping=Container::Vertical(mappings);
    auto browse=Container::Horizontal({previous,next,close});
    auto actions=Container::Horizontal({preview,apply,cancel});
    auto config=Maybe(Container::Vertical({metadata,mapping,browse,actions}),[s]{return !s->tables.empty();});
    auto closeLanding=button(tr("Back"),back);
    auto landing=Maybe(closeLanding,[s]{return s->tables.empty();});
    auto layout=Container::Vertical({fileLine,config,landing});
    auto form=Renderer(layout,[=]{
        if(s->tables.empty()) {
            return vbox({text(tr("Import table")+"   CSV / XLSX")|bold|color(theme::history),separator(),
                paragraph(tr("Choose a file or enter its path.")),
                hbox({path->Render()|bgcolor(theme::paper)|flex,browseFiles->Render(),open->Render()}),
                text(""),paragraph(tr("Holdings: ticker, quantity, average cost, close")),
                paragraph(tr("Price history: ticker, date, close")),text(""),
                paragraph(s->status)|color(theme::warning),landing->Render()})|border|bgcolor(theme::card);
        }
        Elements lines{text(tr("Import table"))|bold|color(theme::history),
            hbox({path->Render()|flex,browseFiles->Render(),open->Render(),nextSheet->Render()}),
            text(s->tables.empty() ? tr("Open file") : s->table().name),
            hbox({mode->Render(),text(s->kind==ImportKind::Holdings ? tr("Replace holdings") : tr("Merge prices")),
                text("  "+tr("Header row")+" "),header->Render()|size(WIDTH,EQUAL,4),text(tr("Date")+" "),date->Render()|flex})};
        lines.push_back(hbox({text(tr("Field"))|size(WIDTH,EQUAL,18),text(tr("Source column"))|size(WIDTH,EQUAL,18),text(tr("Row value"))})|bold);
        for(std::size_t i=0;i<fieldCount;++i) {
            auto name=std::string("—");
            if(!s->tables.empty() && s->columns[i]>=0)name=s->table().rows[s->header][s->columns[i]];
            std::string value;
            if(!s->tables.empty() && s->columns[i]>=0 && std::size_t(s->columns[i])<s->table().rows[s->row].size())
                value=s->table().rows[s->row][s->columns[i]];
            lines.push_back(hbox({mappings[i]->Render()|size(WIDTH,EQUAL,18),text(name)|size(WIDTH,EQUAL,18),text(value)|flex}));
        }
        lines.push_back(hbox({previous->Render(),text(" #"+std::to_string(s->row+1)+" "),next->Render(),text(" "+tr("Close")+" "),close->Render()|flex}));
        lines.push_back(actions->Render());lines.push_back(paragraph(s->status)|color(theme::warning));
        return vbox(std::move(lines))|border;
    });
    return Container::Tab({form,picker.view},&s->pane);
}
}
