#include "WorkbookArchive.hpp"
#include "TableImport.hpp"
#include "Language.hpp"
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <set>

namespace risktree {
namespace {
[[noreturn]] void malformed(){throw std::invalid_argument(tr("Invalid or unsupported worksheet"));}
void need(bool ok){if(!ok)malformed();}
unsigned indexOf(std::string_view s,int base=10){
    unsigned n{};
    auto [p,ec]=std::from_chars(s.data(),s.data()+s.size(),n,base);
    need(ec==std::errc{} && p==s.data()+s.size());
    return n;
}
std::string decode(std::string_view s){
    std::string out;
    while(!s.empty()){
        auto start=s.find('&');out+=s.substr(0,start);
        if(start==s.npos)break;
        auto stop=s.find(';',start+1);need(stop!=s.npos);
        auto entity=s.substr(start+1,stop-start-1);s.remove_prefix(stop+1);
        if(entity=="amp")out+='&';
        else if(entity=="lt")out+='<';
        else if(entity=="gt")out+='>';
        else if(entity=="quot")out+='"';
        else if(entity=="apos")out+='\'';
        else{
            need(entity.starts_with('#'));
            bool hex=entity.starts_with("#x");
            auto u=indexOf(entity.substr(hex?2:1),hex?16:10);
            need(u && u<=0x10ffff && !(u>=0xd800 && u<=0xdfff));
            if(u<128)out+=char(u);
            else{
                int tails=u<0x800?1:u<0x10000?2:3;
                out+=char((tails==1?0xc0:tails==2?0xe0:0xf0)|(u>>(6*tails)));
                for(int n=tails-1;n>=0;--n)out+=char(0x80|((u>>(6*n))&63));
            }
        }
    }
    return out;
}
using Attributes=std::map<std::string,std::string>;
std::string attr(const Attributes& a,const char* key){
    auto it=a.find(key);return it==a.end() ? "" : it->second;
}
std::string local(std::string_view name){return std::string(name.substr(name.rfind(':')+1));}
enum class Event { Start, Text, End };
// Stream elements instead of building a DOM. Declarations and external entities
// are excluded. Text callbacks receive the enclosing element's local name.
template<class Visit> void parseXml(const std::string& xml,Visit visit){
    std::string_view s=xml;
    std::vector<std::string> stack;
    auto spaces=[&]{while(!s.empty() && std::isspace(static_cast<unsigned char>(s.front())))s.remove_prefix(1);};
    auto name=[&]{
        auto n=s.find_first_of(" \t\n\r=/>");need(n && n!=s.npos);
        auto value=std::string(s.substr(0,n));s.remove_prefix(n);return value;
    };
    while(!s.empty()){
        if(s.front()!='<'){
            auto n=s.find('<');auto value=s.substr(0,n);s.remove_prefix(value.size());
            if(!stack.empty())visit(Event::Text,local(stack.back()),Attributes{},decode(value));
            continue;
        }
        if(s.starts_with("<?") || s.starts_with("<!--")){
            auto token=s.starts_with("<?") ? std::string_view("?>") : std::string_view("-->");
            auto n=s.find(token);need(n!=s.npos);s.remove_prefix(n+token.size());continue;
        }
        need(!s.starts_with("<!"));s.remove_prefix(1);
        if(s.starts_with('/')){
            s.remove_prefix(1);auto tag=name();spaces();
            need(s.starts_with('>') && !stack.empty() && stack.back()==tag);
            visit(Event::End,local(tag),Attributes{},std::string{});stack.pop_back();s.remove_prefix(1);continue;
        }
        auto tag=name();Attributes attrs;spaces();
        while(!s.empty() && s.front()!='/' && s.front()!='>'){
            auto key=name();spaces();need(s.starts_with('='));s.remove_prefix(1);spaces();
            need(s.starts_with('"') || s.starts_with('\''));auto q=s.front();s.remove_prefix(1);
            auto n=s.find(q);need(n!=s.npos && attrs.size()<256);
            need(attrs.emplace(key,decode(s.substr(0,n))).second);s.remove_prefix(n+1);spaces();
        }
        visit(Event::Start,local(tag),attrs,std::string{});
        if(s.starts_with("/>")){visit(Event::End,local(tag),Attributes{},std::string{});s.remove_prefix(2);}
        else {need(s.starts_with('>') && stack.size()<128);stack.push_back(tag);s.remove_prefix(1);}
    }
    need(stack.empty());
}
struct Format {bool date=false;unsigned zeros=0;};
Format numberFormat(unsigned id,std::string pattern){
    Format f;
    f.date=(id>=14 && id<=17) || id==22 || (id>=27 && id<=36) || (id>=50 && id<=58);
    bool quote=false,bracket=false;
    for(std::size_t i=0;i<pattern.size();++i){
        char c=pattern[i];
        if(c=='\\' || c=='_'){++i;continue;}
        if(c=='"'){quote=!quote;continue;}
        if(quote)continue;
        if(c=='['){bracket=true;continue;}
        if(c==']'){bracket=false;continue;}
        if(!bracket && (c=='y' || c=='Y' || c=='d' || c=='D'))f.date=true;
    }
    if(pattern.size()<=32 && pattern.find_first_not_of('0')==pattern.npos)f.zeros=pattern.size();
    return f;
}
std::string formatted(std::string v,Format f,bool epoch1904){
    if(v.empty())return v;
    if(f.date){
        double serial{};auto [p,ec]=std::from_chars(v.data(),v.data()+v.size(),serial);
        need(ec==std::errc{} && p==v.data()+v.size() && std::isfinite(serial) && serial>=0 && serial<=2958465);
        int n=static_cast<int>(serial);need(epoch1904 || n!=60);
        using namespace std::chrono;
        auto epoch=epoch1904 ? 1904y/January/1 : 1899y/December/31;
        year_month_day date{sys_days{epoch}+days{n-(!epoch1904 && n>60)}};
        need(int(date.year())<=9999);
        char buf[16];std::snprintf(buf,sizeof(buf),"%04d-%02u-%02u",int(date.year()),unsigned(date.month()),unsigned(date.day()));
        return buf;
    }
    if(v.size()<f.zeros && v.find_first_not_of("0123456789")==v.npos)v.insert(0,f.zeros-v.size(),'0');
    return v;
}
struct Budget {std::size_t cells=0,text=0,rows=0;};
ImportTable readSheet(const std::string& xml,std::string label,const std::vector<std::string>& shared,
    const std::vector<Format>& formats,bool epoch,Budget& budget){
    ImportTable table{std::move(label),{}};
    std::string type,value;
    unsigned row=0,col=0,style=0;
    bool sheetData=false,inCell=false,formula=false;
    parseXml(xml,[&](Event e,const auto& tag,const Attributes& a,const std::string& text){
        if(tag=="sheetData"){sheetData=e!=Event::End;return;}
        if(!sheetData)return;
        if(e==Event::Start && tag=="row"){
            auto ref=attr(a,"r");row=ref.empty()?table.rows.size()+1:indexOf(ref);
            need(row>table.rows.size() && row<=100000);
            budget.rows+=row-table.rows.size();need(budget.rows<=200000);
            table.rows.resize(row);
        }
        if(e==Event::Start && tag=="c"){
            need(row>0 && !inCell);auto ref=attr(a,"r");
            col=table.rows.back().size()+1;
            if(!ref.empty()){
                std::size_t i=0;col=0;
                while(i<ref.size() && ref[i]>='A' && ref[i]<='Z'){col=col*26+ref[i++]-'A'+1;need(col<=256);}
                need(col && indexOf(ref.substr(i))==row);
            }
            need(col<=256 && col>table.rows.back().size());
            budget.cells+=col-table.rows.back().size();need(budget.cells<=1000000);
            type=attr(a,"t");value.clear();auto index=attr(a,"s");style=index.empty()?0:indexOf(index);
            formula=false;inCell=true;
        }
        if(!inCell)return;
        if(e==Event::Start && tag=="f")formula=true;
        if(e==Event::Text && (tag=="v" || (type=="inlineStr" && tag=="t")))value+=text;
        if(e==Event::End && tag=="c"){
            if(type=="s"){auto index=indexOf(value);need(index<shared.size());value=shared[index];}
            else if(type=="e" || (formula && value.empty()))value="#XLSX_ERROR";
            else if(type=="n" || type.empty()){
                need(!style || style<formats.size());
                if(style<formats.size())value=formatted(value,formats[style],epoch);
            } else if(type=="d" && value.size()>10 && value[10]=='T')value.resize(10);
            budget.text+=value.size();need(budget.text<=32*1024*1024);
            table.rows.back().resize(col);table.rows.back().back()=std::move(value);inCell=false;
        }
    });
    if(table.rows.empty())table.rows.emplace_back();
    return table;
}
struct Relationship {std::string path,type;};
}
std::vector<ImportTable> openWorkbook(const std::filesystem::path& path){
    xlsx::WorkbookArchive archive(path);
    std::map<std::string,Relationship> relationships;
    std::vector<std::string> shared;
    std::vector<Format> formats;
    parseXml(archive.read("xl/_rels/workbook.xml.rels"),[&](Event e,const auto& tag,const auto& a,const auto&){
        if(e!=Event::Start || tag!="Relationship" || attr(a,"TargetMode")=="External")return;
        auto dest=attr(a,"Target");need(!dest.empty());
        auto member=dest.front()=='/' ? dest.substr(1) : "xl/"+dest;
        relationships[attr(a,"Id")]={std::filesystem::path(member).lexically_normal().generic_string(),attr(a,"Type")};
    });
    for(const auto& [id,r]:relationships){
        if(r.type.ends_with("/sharedStrings")){
            bool item=false,phonetic=false;
            parseXml(archive.read(r.path),[&](Event e,const auto& tag,const auto&,const std::string& s){
                if(tag=="si"){if(e==Event::Start){need(shared.size()<1000000);shared.emplace_back();item=true;}if(e==Event::End)item=false;}
                if(tag=="rPh")phonetic=e!=Event::End;
                if(e==Event::Text && tag=="t" && item && !phonetic)shared.back()+=s;
            });
        }
        if(r.type.ends_with("/styles")){
            std::map<unsigned,std::string> custom;bool styles=false;
            parseXml(archive.read(r.path),[&](Event e,const auto& tag,const auto& a,const auto&){
                if(tag=="cellXfs")styles=e!=Event::End;
                if(e==Event::Start && tag=="numFmt")custom[indexOf(attr(a,"numFmtId"))]=attr(a,"formatCode");
                if(e==Event::Start && styles && tag=="xf"){
                    auto key=attr(a,"numFmtId");auto n=key.empty()?0:indexOf(key);
                    formats.push_back(numberFormat(n,custom[n]));
                }
            });
        }
    }
    bool epoch=false;
    std::vector<std::pair<std::string,std::string>> sheets;
    parseXml(archive.read("xl/workbook.xml"),[&](Event e,const auto& tag,const auto& a,const auto&){
        if(e!=Event::Start)return;
        if(tag=="workbookPr"){auto v=attr(a,"date1904");epoch=v=="1" || v=="true";}
        if(tag=="sheet"){
            std::string id;
            for(const auto& [key,val]:a)if(local(key)=="id")id=val;
            auto it=relationships.find(id);need(it!=relationships.end());
            if(it->second.type.ends_with("/worksheet"))sheets.emplace_back(attr(a,"name"),it->second.path);
        }
    });
    need(!sheets.empty() && sheets.size()<=64);
    std::vector<ImportTable> result;Budget budget;
    for(const auto& [name,member]:sheets)
        result.push_back(readSheet(archive.read(member),name,shared,formats,epoch,budget));
    return result;
}
}
