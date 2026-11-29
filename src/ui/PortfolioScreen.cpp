#include "Language.hpp"
#include "ui/ImportScreen.hpp"
#include "ui/Charts.hpp"
#include "ui/PortfolioScreen.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <utility>
namespace risktree::ui {
namespace {
double parse(const std::string& text) {
    double value=0;const auto converted=std::from_chars(text.data(),text.data()+text.size(),value);
    if(converted.ec!=std::errc{} || converted.ptr!=text.data()+text.size() || !std::isfinite(value))
        throw std::invalid_argument("Quantity and average cost must be finite numbers without spaces");
    return value;
}
std::string number(double value) { char buffer[64];auto end=std::to_chars(buffer,buffer+sizeof(buffer),value);return {buffer,end.ptr}; }
}
struct PortfolioScreen::Impl {
    explicit Impl(AppController& app):app(app) { refresh(); }
    AppController& app;
    PortfolioForm form,originalForm,loadedForm;
    bool adding=false;
    std::string holdings="portfolio.csv",prices="prices.csv",feedback;
    int selected=0;
    std::vector<std::string> entries;
    std::optional<PortfolioAction> action;
    std::optional<Position> position;
    std::string target,day;
    std::filesystem::path savedHoldings,savedPrices;
    std::optional<PricePoint> initial;
    std::optional<double> close;
    ftxui::Box acceptBox,cancelBox;
    bool cancelSelected=false,choosingPrices=false;
    int page=0,observation=0;
    std::vector<std::string> dates;
    bool hasExistingHistory() const {
        return std::any_of(app.state().history.begin(),app.state().history.end(),[&](const auto& series){
            return series.ticker()==form.ticker && !series.empty();
        });
    }
    void selectDay() {
        if (observation<0 || static_cast<std::size_t>(observation)>=dates.size()) return;
        for(const auto& series:app.state().history) if(series.ticker()==form.ticker) {
            const auto& point=series.at(observation);
            form.date=point.date;form.close=number(point.close);
        }
    }
    std::vector<std::weak_ptr<ftxui::ComponentBase>> controls,inputs;
    void refresh() {
        dates.clear();entries.clear();for(const auto& p:app.state().portfolio.positions()) entries.push_back(p.ticker+tr(" | qty ")+number(p.quantity));
        if(entries.empty()) { entries.push_back(tr("(no holdings)"));selected=0;form={};loadedForm={};return; }
        if(selected<0 || static_cast<std::size_t>(selected)>=app.state().portfolio.size()) selected=0;
        const auto& p=app.state().portfolio.at(static_cast<std::size_t>(selected));
        form={p.ticker,number(p.quantity),number(p.averageCost),p.assetClass};
        if(app.state().historical) form.date=app.state().historical->endDate;
        for(const auto& series:app.state().history) if(series.ticker()==p.ticker)
            for(const auto& point:series.points()) dates.push_back(point.date+"   "+number(point.close));
        observation=std::max(0,static_cast<int>(dates.size())-1);
        if(page==1) selectDay();
        else for(const auto& series:app.state().history) if(series.ticker()==p.ticker) {
            if(const auto i=series.findDate(form.date)) form.close=number(series.at(*i).close);
        }
        loadedForm=form;
    }
};
PortfolioScreen::PortfolioScreen(AppController& app):impl_(std::make_shared<Impl>(app)) {}
void PortfolioScreen::refresh() {cancel();impl_->feedback.clear();impl_->page=0;impl_->adding=false;impl_->refresh();}
void PortfolioScreen::openImport() {impl_->page=2;}
void PortfolioScreen::select(std::size_t index) {
    if(index>=impl_->app.state().portfolio.size()) throw std::out_of_range("No holding at selected index");
    impl_->selected=static_cast<int>(index);impl_->refresh();cancel();
}
void PortfolioScreen::setForm(PortfolioForm form) {impl_->form=std::move(form);}
PortfolioForm PortfolioScreen::form() const {return impl_->form;}
void PortfolioScreen::setPaths(std::string holdings,std::string prices) {impl_->holdings=std::move(holdings);impl_->prices=std::move(prices);}
bool PortfolioScreen::pending() const {return impl_->action.has_value();}
const std::string& PortfolioScreen::feedback() const {return impl_->feedback;}
bool PortfolioScreen::typing() const {for(const auto& weak:impl_->inputs) if(const auto input=weak.lock();input && input->Focused()) return true;return false;}
void PortfolioScreen::cancel() {impl_->action.reset();impl_->position.reset();}
bool PortfolioScreen::stage(PortfolioAction action) {
    cancel();auto& s=*impl_;
    try {
        switch(action) {
        case PortfolioAction::Add: case PortfolioAction::Change: {
            Position p{s.form.ticker,parse(s.form.quantity),parse(s.form.averageCost),s.form.assetClass};
            auto trial=s.app.state().portfolio;
            s.initial.reset();
            if(!s.form.close.empty()) {
                const double close=parse(s.form.close);
                if(action==PortfolioAction::Add || s.form.date!=s.loadedForm.date ||
                   s.loadedForm.close.empty() || close!=parse(s.loadedForm.close))
                    s.initial=PricePoint{s.form.date,close};
            }
            s.target.clear();
            if(action==PortfolioAction::Add) {
                trial.add(p);
            }
            else {
                s.target=s.app.state().portfolio.at(static_cast<std::size_t>(s.selected)).ticker;
                trial.update(s.target,p);
            }
            s.position=std::move(p);break;
        }
        case PortfolioAction::Demo: case PortfolioAction::New: break;
        case PortfolioAction::SetPrice: case PortfolioAction::DeletePrice:
            s.target=s.app.state().portfolio.at(s.selected).ticker;s.day=s.form.date;
            s.close=action==PortfolioAction::SetPrice ? std::optional<double>(parse(s.form.close)) : std::nullopt;
            break;
        case PortfolioAction::Delete:
            s.target=s.app.state().portfolio.at(static_cast<std::size_t>(s.selected)).ticker;break;
        case PortfolioAction::Save: case PortfolioAction::Load:
            if(s.holdings.empty() || s.prices.empty()) throw std::invalid_argument("Both CSV paths are required");
            s.savedHoldings=std::u8string(s.holdings.begin(),s.holdings.end());
            s.savedPrices=std::u8string(s.prices.begin(),s.prices.end());break;
        default: throw std::invalid_argument("Invalid portfolio action");
        }
        s.action=action;s.cancelSelected=false;
        const auto& label=action==PortfolioAction::Add ? tr("ADD ") : action==PortfolioAction::Change ? tr("CHANGE ") :
            action==PortfolioAction::Delete ? tr("DELETE ") : action==PortfolioAction::Save ? tr("SAVE CSV ") : tr("LOAD CSV ");
        const auto detail=s.position ? s.position->ticker+tr(" qty=")+number(s.position->quantity)+tr(" cost=")+number(s.position->averageCost)
            : action==PortfolioAction::Delete ? s.target : s.holdings+" + "+s.prices;
        s.feedback=std::string(tr("Confirm "))+label+detail+tr("? Enter = confirm | Esc = cancel");
        if(s.position && s.initial) {
            std::optional<double> previous;
            const auto& history=s.app.state().history;
            auto series=std::find_if(history.begin(),history.end(),[&](const auto& item){
                return item.ticker()==s.position->ticker;
            });
            if(series==history.end() && action==PortfolioAction::Change)
                series=std::find_if(history.begin(),history.end(),[&](const auto& item){return item.ticker()==s.target;});
            if(series!=history.end())
                if(const auto index=series->findDate(s.initial->date)) previous=series->at(*index).close;
            s.feedback+="   "+s.initial->date+"   "+tr("Close")+" "+
                (previous ? number(*previous)+" -> " : "")+number(s.initial->close);
        }
        if(action==PortfolioAction::Demo) s.feedback=tr("Restore example")+"? Enter / Esc";
        if(action==PortfolioAction::New) s.feedback=tr("Start empty? Unsaved data will be replaced. Enter / Esc");
        if(action==PortfolioAction::SetPrice || action==PortfolioAction::DeletePrice)
            s.feedback=tr("Confirm ")+s.target+" "+s.day+" "+(s.close ? number(*s.close) : tr("Delete"))+" (Enter / Esc)";
        if(action==PortfolioAction::Save) s.feedback+=tr(" (existing CSV files will be overwritten)");
        return true;
    } catch(const std::exception& e) {s.feedback="Error: "+std::string(e.what());return false;}
}
bool PortfolioScreen::confirm() {
    auto& s=*impl_;if(!s.action) {s.feedback="No action to confirm";return false;}
    bool ok=false;
    switch(*s.action) {
    case PortfolioAction::Add: ok=s.app.addPosition(*s.position,s.initial);break;
    case PortfolioAction::Change: ok=s.app.updatePosition(s.target,*s.position,s.initial);break;
    case PortfolioAction::Delete: ok=s.app.removePosition(s.target);break;
    case PortfolioAction::Demo: ok=s.app.resetDemo();s.page=0;break;
    case PortfolioAction::New: ok=s.app.replaceData({},{});s.page=0;break;
    case PortfolioAction::SetPrice: case PortfolioAction::DeletePrice: ok=s.app.editPrice(s.target,s.day,s.close);break;
    case PortfolioAction::Save: ok=s.app.saveData(s.savedHoldings,s.savedPrices);break;
    case PortfolioAction::Load: ok=s.app.loadData(s.savedHoldings,s.savedPrices);break;
    }
    cancel();s.feedback=s.app.view().feedback;if(ok) {s.adding=false;s.refresh();}return ok;
}
ftxui::Component PortfolioScreen::component(std::function<void()> back) {
    using namespace ftxui;auto s=impl_;
    MenuOption option;option.on_change=[s]{s->refresh();};
    auto list=Menu(&s->entries,&s->selected,option);
    InputOption single; single.multiline=false;
    auto ticker=Input(&s->form.ticker,&tr("Ticker"),single),quantity=Input(&s->form.quantity,&tr("Quantity"),single),cost=Input(&s->form.averageCost,&tr("Average cost"),single);
    auto category=Input(&s->form.assetClass,&tr("Unclassified"),single);
    auto holdings=Input(&s->holdings,&tr("Holdings CSV"),single),prices=Input(&s->prices,&tr("Prices CSV"),single);
    // Capture a lightweight screen facade, not a raw pointer to its owner.
    auto self=*this;
    auto add=Button(&tr("Add"),[s,ticker]{
        s->originalForm=s->form;s->adding=true;
        s->form={"","1","","",s->originalForm.date,""};
        if(s->form.date.empty()) {
            const auto today=std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now());
            const std::chrono::year_month_day date{today};
            std::ostringstream out;out<<int(date.year())<<'-'<<std::setw(2)<<std::setfill('0')<<unsigned(date.month())<<'-'<<std::setw(2)<<unsigned(date.day());
            s->form.date=out.str();
        }
        s->feedback.clear();ticker->TakeFocus();
    },actionStyle());
    auto change=Button(&tr("Edit"),[self]() mutable{self.stage(PortfolioAction::Change);},actionStyle(true));
    auto remove=Button(&tr("Delete"),[self]() mutable{self.stage(PortfolioAction::Delete);},actionStyle());
    auto save=Button(&tr("Save CSV"),[self]() mutable{self.stage(PortfolioAction::Save);},actionStyle());
    auto load=Button(&tr("Load CSV"),[self]() mutable{self.stage(PortfolioAction::Load);},actionStyle());
    auto date=Input(&s->form.date,"YYYY-MM-DD",single);
    auto close=Input(&s->form.close,&tr("Initial close"),single);
    auto pricePage=Button(&tr("Price history"),[s]{s->page=1;s->refresh();},actionStyle());
    auto newBook=Button(&tr("New portfolio"),[self]() mutable{self.stage(PortfolioAction::New);},actionStyle());
    auto leave=Button(&tr("Back"),std::move(back));
    auto buttons=Container::Horizontal({add,change,remove,leave});
    auto confirmAdd=Button(&tr("Confirm addition"),[self,s]() mutable{
        if(s->form.close.empty() && !s->hasExistingHistory()){s->feedback="Error: Enter an initial close";return;}
        self.stage(PortfolioAction::Add);
    },actionStyle(true));
    auto cancelAdd=Button(&tr("Cancel addition"),[s,list]{
        s->form=s->originalForm;s->adding=false;s->feedback.clear();list->TakeFocus();
    },actionStyle());
    auto draftButtons=Container::Horizontal({confirmAdd,cancelAdd});
    auto files=Button(&tr("Manage files"),[s]{s->feedback.clear();s->page=3;},actionStyle());
    auto import=Button(&tr("Import table"),[s]{s->page=2;},actionStyle());
    auto tools=Container::Horizontal({pricePage,files,import});
    s->inputs={ticker,quantity,cost,category,holdings,prices,date,close};
    s->controls={list,ticker,quantity,cost,category,date,close,pricePage,files,import,add,change,remove,leave};
    auto layout=Container::Vertical({Maybe(list,[s]{return !s->adding;}),ticker,quantity,cost,category,date,close,
        Maybe(tools,[s]{return !s->adding;}),Maybe(buttons,[s]{return !s->adding;}),
        Maybe(draftButtons,[s]{return s->adding;})});
    auto renderer=Renderer(layout,[s,list,ticker,quantity,cost,category,date,close,tools,buttons,draftButtons] {
        auto field=[](const std::string& label,const Component& control) {
            return vbox({text(label)|color(theme::history),control->Render()|bgcolor(theme::paper)|xflex})|flex;
        };
        return vbox({text(s->adding ? tr("New asset") : tr("Portfolio editor | select holding, edit fields, then action"))|bold|color(theme::history),
            s->adding ? text("") : list->Render()|vscroll_indicator|yframe|size(HEIGHT,LESS_THAN,4),
            separator(),hbox({field(tr("Ticker"),ticker),text("  "),field(tr("Quantity"),quantity)}),
            hbox({field(tr("Average cost"),cost),text("  "),field(tr("Asset class"),category)}),
            hbox({field(tr("Date"),date),text("  "),field(tr("Close"),close)}),
            (s->adding ? draftButtons : buttons)->Render(),paragraph(localizedStatus(s->feedback.empty() && s->adding && s->hasExistingHistory()
                ? "Use existing price history" : s->feedback))|color(theme::warning),
            separator(),s->adding ? text("") : tools->Render()})|border|bgcolor(theme::card);
    });
    MenuOption datesOption;datesOption.on_change=[s]{s->selectDay();};
    auto days=Menu(&s->dates,&s->observation,datesOption);
    auto editDay=Input(&s->form.date,"YYYY-MM-DD",single),editClose=Input(&s->form.close,&tr("Close"),single);
    s->inputs.push_back(editDay);s->inputs.push_back(editClose);
    auto set=Button(&tr("Set close"),[self]() mutable{self.stage(PortfolioAction::SetPrice);},actionStyle(true));
    auto del=Button(&tr("Delete date"),[self]() mutable{self.stage(PortfolioAction::DeletePrice);},actionStyle());
    auto done=Button(&tr("Back"),[s]{s->page=0;s->refresh();});
    auto priceButtons=Container::Horizontal({set,del,done});
    auto history=Renderer(Container::Vertical({days,editDay,editClose,priceButtons}),[=]{
        return vbox({text(tr("Price history")+"   "+s->form.ticker)|bold,days->Render()|vscroll_indicator|yframe|flex,
            hbox({text(tr("Date")),text("  "),editDay->Render(),text("   "+tr("Close")+"  "),editClose->Render()}),
            priceButtons->Render(),paragraph(localizedStatus(s->feedback))})|border;
    });
    auto importer=importScreen(s->app,[s]{s->page=0;s->refresh();},s->inputs);
    auto restore=Button(&tr("Restore example"),[self]() mutable{self.stage(PortfolioAction::Demo);},actionStyle());
    auto leaveFiles=Button(&tr("Back"),[s]{s->page=0;},actionStyle());
    auto fileActions=Container::Horizontal({save,load});
    auto resetActions=Container::Horizontal({newBook,restore,leaveFiles});
    auto picker=filePicker(false,[s](std::string path){
        (s->choosingPrices ? s->prices : s->holdings)=std::move(path);
        s->page=3;
    },[s]{s->page=3;});
    auto browsePath=[s,refresh=picker.refresh](bool prices){
        s->choosingPrices=prices;refresh();s->page=4;
    };
    auto findHoldings=Button(&tr("Browse holdings"),[browsePath]{browsePath(false);},actionStyle());
    auto findPrices=Button(&tr("Browse prices"),[browsePath]{browsePath(true);},actionStyle());
    auto holdingRow=Container::Horizontal({holdings,findHoldings});
    auto priceRow=Container::Horizontal({prices,findPrices});
    auto importExternal=Button(&tr("Import CSV / Excel"),[s]{s->page=2;},actionStyle());
    auto filePage=Renderer(Container::Vertical({holdingRow,priceRow,fileActions,importExternal,resetActions}),[=]{
        return vbox({text(tr("Portfolio files"))|bold|color(theme::history),
            paragraph(tr("Save or reopen your holdings and price history together. Type new filenames to save another copy.")),
            text(tr("Holdings CSV")),hbox({holdings->Render()|bgcolor(theme::paper)|flex,findHoldings->Render()}),
            text(tr("Prices CSV")),hbox({prices->Render()|bgcolor(theme::paper)|flex,findPrices->Render()}),
            fileActions->Render(),paragraph(localizedStatus(s->feedback.empty() && s->adding && s->hasExistingHistory()
                ? "Use existing price history" : s->feedback))|color(theme::warning),
            separator(),importExternal->Render(),separator(),resetActions->Render()})|border|bgcolor(theme::card);
    });
    auto pages=Container::Tab({renderer,history,importer,filePage,picker.view},&s->page);
    auto surface=Renderer(pages,[s,self,pages]{
        if(!self.pending())return pages->Render();
        auto action=[](const std::string& label,bool selected,Box& box){
            return text("  "+label+"  ")|color(selected ? theme::card : theme::ink)
                |bgcolor(selected ? theme::history : theme::grid)|reflect(box);
        };
        return vbox({text(tr("Review change"))|bold,separator(),paragraph(localizedStatus(s->feedback)),
            text(""),hbox({action(tr("Confirm change"),!s->cancelSelected,s->acceptBox),text("  "),
            action(tr("Cancel change"),s->cancelSelected,s->cancelBox)})})|border|bgcolor(theme::card);
    });
    return CatchEvent(surface,[s,self,ticker,quantity,cost,category,date,close,confirmAdd,cancelAdd](Event event) mutable {
        if(self.pending()) {
            bool accept=event==Event::Return && !s->cancelSelected;
            bool cancel=event==Event::Escape || (event==Event::Return && s->cancelSelected);
            if(event.is_mouse() && event.mouse().button==Mouse::Left && event.mouse().motion==Mouse::Pressed) {
                accept=s->acceptBox.Contain(event.mouse().x,event.mouse().y);
                cancel=s->cancelBox.Contain(event.mouse().x,event.mouse().y);
            }
            if(accept)self.confirm();
            else if(cancel){self.cancel();s->feedback="Cancelled";}
            else if(event==Event::Tab || event==Event::TabReverse || event==Event::ArrowLeft || event==Event::ArrowRight)
                s->cancelSelected=!s->cancelSelected;
            return true;
        }
        if(s->adding && (event==Event::Tab || event==Event::TabReverse)) {
            Components fields{ticker,quantity,cost,category,date,close,confirmAdd,cancelAdd};
            std::size_t current=0;
            for(std::size_t i=0;i<fields.size();++i)if(fields[i]->Focused())current=i;
            fields[(current+(event==Event::Tab ? 1 : fields.size()-1))%fields.size()]->TakeFocus();
            return true;
        }
        if(s->page==0 && (event==Event::Tab || event==Event::TabReverse)) {
            std::size_t index=0;for(std::size_t i=0;i<s->controls.size();++i) if(const auto control=s->controls[i].lock();control && control->Focused()) {index=i;break;}
            const auto next=event==Event::Tab ? (index+1)%s->controls.size() : (index+s->controls.size()-1)%s->controls.size();
            if(const auto control=s->controls[next].lock()) control->TakeFocus();return true;
        }
        return false;
    });
}
} // namespace risktree::ui
