#include "ui/ImportScreen.hpp"
#include "ui/Charts.hpp"
#include "TableImport.hpp"
#include "Language.hpp"
#include <charconv>

namespace risktree::ui {
namespace {
struct ImportForm {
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
}
ftxui::Component importScreen(AppController& app,std::function<void()> back,
    std::vector<std::weak_ptr<ftxui::ComponentBase>>& inputs) {
    using namespace ftxui;
    auto s=std::make_shared<ImportForm>();
    auto button=[s](std::string& label, std::function<void()> fn) {
        return Button(&label,[s,fn]{try {fn();} catch(const std::exception& e){s->preview.reset();s->status=localizedStatus(e.what());}},ButtonOption::Ascii());
    };
    InputOption single;single.multiline=false;
    auto input=[&](std::string& value,const char* hint,std::function<void()> change) {
        auto opt=single;opt.on_change=change;
        auto field=Input(&value,hint,opt);inputs.push_back(field);return field;
    };
    auto path=input(s->path,"data/...",[s]{s->invalidate();s->tables.clear();});
    auto open=button(tr("Open file"),[s,&app] {
        s->tables.clear();s->invalidate();s->sheet=0;s->tables=openTables(std::filesystem::u8path(s->path));s->selectSheet();
        if(s->date.empty() && app.state().historical) s->date=app.state().historical->endDate;
    });
    auto nextSheet=button(tr("Next sheet"),[s]{if(!s->tables.empty()){s->sheet=(s->sheet+1)%s->tables.size();s->selectSheet();}});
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
        if(!values.empty())s->status+="   "+values.back().date+"   "+std::to_string(values.back().close);
    });
    auto apply=button(tr("Confirm import"),[s,&app,back]{
        if(!s->preview || s->revision!=app.state().revision)throw std::invalid_argument(tr("Preview first"));
        if(!app.replaceData(s->preview->portfolio,s->preview->history))throw std::runtime_error(app.view().feedback);
        s->invalidate();back();
    });
    auto cancel=button(tr("Back"),back);
    auto fileLine=Container::Horizontal({path,open,nextSheet});
    auto metadata=Container::Horizontal({mode,header,date});
    auto mapping=Container::Vertical(mappings);
    auto browse=Container::Horizontal({previous,next,close});
    auto actions=Container::Horizontal({preview,apply,cancel});
    auto layout=Container::Vertical({fileLine,metadata,mapping,browse,actions});
    return Renderer(layout,[=]{
        Elements lines{text(tr("Import table"))|bold|color(theme::history),
            hbox({path->Render()|flex,open->Render(),nextSheet->Render()}),
            text(s->tables.empty() ? tr("Open file") : s->table().name),
            hbox({mode->Render(),text(s->kind==ImportKind::Holdings ? tr("Replace holdings") : tr("Merge prices")),
                text("  "+tr("Header row")+" "),header->Render()|size(WIDTH,EQUAL,4),text(tr("Date")+" "),date->Render()|flex})};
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
}
}
