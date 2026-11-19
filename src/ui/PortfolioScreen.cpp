#include "Language.hpp"
#include "ui/Charts.hpp"
#include "ui/PortfolioScreen.hpp"
#include <charconv>
#include <cmath>
#include <iomanip>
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
std::string number(double value) { std::ostringstream out;out<<std::setprecision(17)<<value;return out.str(); }
}
struct PortfolioScreen::Impl {
    explicit Impl(AppController& app):app(app) { refresh(); }
    AppController& app;
    PortfolioForm form;
    std::string holdings="portfolio.csv",prices="prices.csv",feedback;
    int selected=0;
    std::vector<std::string> entries;
    std::optional<PortfolioAction> action;
    std::optional<Position> position;
    std::string target,savedHoldings,savedPrices;
    std::vector<std::weak_ptr<ftxui::ComponentBase>> controls,inputs;
    void refresh() {
        entries.clear();for(const auto& p:app.state().portfolio.positions()) entries.push_back(p.ticker+tr(" | qty ")+number(p.quantity));
        if(entries.empty()) { entries.push_back(tr("(no holdings)"));selected=0;form={};return; }
        if(selected<0 || static_cast<std::size_t>(selected)>=app.state().portfolio.size()) selected=0;
        const auto& p=app.state().portfolio.at(static_cast<std::size_t>(selected));
        form={p.ticker,number(p.quantity),number(p.averageCost),p.assetClass};
    }
};
PortfolioScreen::PortfolioScreen(AppController& app):impl_(std::make_shared<Impl>(app)) {}
void PortfolioScreen::refresh() {cancel();impl_->feedback.clear();impl_->refresh();}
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
            if(action==PortfolioAction::Add) trial.add(p);
            else {
                s.target=s.app.state().portfolio.at(static_cast<std::size_t>(s.selected)).ticker;
                trial.update(s.target,p);
            }
            s.position=std::move(p);break;
        }
        case PortfolioAction::Delete:
            s.target=s.app.state().portfolio.at(static_cast<std::size_t>(s.selected)).ticker;break;
        case PortfolioAction::Save: case PortfolioAction::Load:
            if(s.holdings.empty() || s.prices.empty()) throw std::invalid_argument("Both CSV paths are required");
            s.savedHoldings=s.holdings;s.savedPrices=s.prices;break;
        default: throw std::invalid_argument("Invalid portfolio action");
        }
        s.action=action;
        const auto& label=action==PortfolioAction::Add ? tr("ADD ") : action==PortfolioAction::Change ? tr("CHANGE ") :
            action==PortfolioAction::Delete ? tr("DELETE ") : action==PortfolioAction::Save ? tr("SAVE CSV ") : tr("LOAD CSV ");
        const auto detail=s.position ? s.position->ticker+tr(" qty=")+number(s.position->quantity)+tr(" cost=")+number(s.position->averageCost)
            : action==PortfolioAction::Delete ? s.target : s.savedHoldings+" + "+s.savedPrices;
        s.feedback=std::string(tr("Confirm "))+label+detail+tr("? Enter = confirm | Esc = cancel");
        if(action==PortfolioAction::Save) s.feedback+=tr(" (existing CSV files will be overwritten)");
        return true;
    } catch(const std::exception& e) {s.feedback="Error: "+std::string(e.what());return false;}
}
bool PortfolioScreen::confirm() {
    auto& s=*impl_;if(!s.action) {s.feedback="No action to confirm";return false;}
    bool ok=false;
    switch(*s.action) {
    case PortfolioAction::Add: ok=s.app.addPosition(*s.position);break;
    case PortfolioAction::Change: ok=s.app.updatePosition(s.target,*s.position);break;
    case PortfolioAction::Delete: ok=s.app.removePosition(s.target);break;
    case PortfolioAction::Save: ok=s.app.saveData(s.savedHoldings,s.savedPrices);break;
    case PortfolioAction::Load: ok=s.app.loadData(s.savedHoldings,s.savedPrices);break;
    }
    cancel();s.feedback=s.app.view().feedback;if(ok) s.refresh();return ok;
}
ftxui::Component PortfolioScreen::component(std::function<void()> back) {
    using namespace ftxui;auto s=impl_;
    MenuOption option;option.on_change=[s]{s->refresh();};
    auto list=Menu(&s->entries,&s->selected,option);
    auto ticker=Input(&s->form.ticker,&tr("Ticker")),quantity=Input(&s->form.quantity,&tr("Quantity")),cost=Input(&s->form.averageCost,&tr("Average cost"));
    InputOption single; single.multiline=false;
    auto category=Input(&s->form.assetClass,&tr("Unclassified"),single);
    auto holdings=Input(&s->holdings,&tr("Holdings CSV")),prices=Input(&s->prices,&tr("Prices CSV"));
    // Capture a lightweight screen facade, not a raw pointer to its owner.
    auto self=*this;
    auto add=Button(&tr("Add"),[self]() mutable{self.stage(PortfolioAction::Add);});
    auto change=Button(&tr("Edit"),[self]() mutable{self.stage(PortfolioAction::Change);});
    auto remove=Button(&tr("Delete"),[self]() mutable{self.stage(PortfolioAction::Delete);});
    auto save=Button(&tr("Save CSV"),[self]() mutable{self.stage(PortfolioAction::Save);});
    auto load=Button(&tr("Load CSV"),[self]() mutable{self.stage(PortfolioAction::Load);});
    auto leave=Button(&tr("Back"),std::move(back));
    auto buttons=Container::Horizontal({add,change,remove,save,load,leave});
    s->inputs={ticker,quantity,cost,category,holdings,prices};
    s->controls={list,ticker,quantity,cost,category,holdings,prices,add,change,remove,save,load,leave};
    auto layout=Container::Vertical({list,ticker,quantity,cost,category,holdings,prices,buttons});
    auto renderer=Renderer(layout,[s,list,ticker,quantity,cost,category,holdings,prices,buttons] {
        return vbox({text(tr("Portfolio editor | select holding, edit fields, then action"))|bold|color(theme::history),
            list->Render()|vscroll_indicator|frame|size(HEIGHT,LESS_THAN,4)|flex,
            hbox({text(tr("Ticker:   ")),ticker->Render()}),hbox({text(tr("Quantity: ")),quantity->Render()}),
            hbox({text(tr("Avg cost: ")),cost->Render()}),hbox({text(tr("Asset class: ")),category->Render()}),separator(),
            hbox({text(tr("Holdings CSV: ")),holdings->Render()}),hbox({text(tr("Prices CSV:   ")),prices->Render()}),
            buttons->Render(),paragraph(localizedStatus(s->feedback))|color(theme::warning),
            text(tr("Tab/Shift+Tab focus | Enter action/confirm | Esc cancel/back"))})|border;
    });
    return CatchEvent(renderer,[s,self](Event event) mutable {
        if(self.pending()) {
            if(event==Event::Return) {self.confirm();return true;}
            if(event==Event::Escape) {self.cancel();s->feedback="Cancelled";return true;}
            return true; // Freeze selection and fields while confirming a snapshot.
        }
        if(event==Event::Tab || event==Event::TabReverse) {
            std::size_t index=0;for(std::size_t i=0;i<s->controls.size();++i) if(const auto control=s->controls[i].lock();control && control->Focused()) {index=i;break;}
            const auto next=event==Event::Tab ? (index+1)%s->controls.size() : (index+s->controls.size()-1)%s->controls.size();
            if(const auto control=s->controls[next].lock()) control->TakeFocus();return true;
        }
        return false;
    });
}
} // namespace risktree::ui
