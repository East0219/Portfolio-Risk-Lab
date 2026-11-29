#include "TableImport.hpp"
#include "CsvStorage.hpp"
#include "Language.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <map>
#include <set>

namespace risktree {
namespace {
std::string trim(std::string s) {
    auto first=s.find_first_not_of(" \t");
    return first==s.npos ? "" : s.substr(first,s.find_last_not_of(" \t")-first+1);
}
double numeric(std::string s) {
    if(auto comma=s.find(',');comma!=s.npos) {
        const auto sign=(!s.empty() && (s.front()=='-' || s.front()=='+')) ? 1u : 0u;
        const auto decimal=s.find('.');
        auto integer=s.substr(sign,decimal==s.npos ? s.npos : decimal-sign);
        auto groups=integer.find(',');
        if(groups==0 || groups>3) throw std::invalid_argument(tr("Invalid number")+" "+s);
        for(std::size_t i=0;i<integer.size();++i) {
            bool separator=i>=groups && (i-groups)%4==0;
            if(separator ? integer[i]!=',' : integer[i]<'0' || integer[i]>'9')
                throw std::invalid_argument(tr("Invalid number")+" "+s);
        }
        if((integer.size()-groups)%4 || (decimal!=s.npos && s.find(',',decimal)!=s.npos))
            throw std::invalid_argument(tr("Invalid number")+" "+s);
        std::erase(s,',');
    }
    double v{};
    auto end=s.data()+s.size();
    auto [p,ec]=std::from_chars(s.data(),end,v);
    if(ec!=std::errc{} || p!=end || !std::isfinite(v)) throw std::invalid_argument(tr("Invalid number")+" "+s);
    return v;
}
}

std::vector<ImportTable> openTables(const std::filesystem::path& path) {
    auto ext=path.extension().string();
    for(auto& c:ext) if(c>='A' && c<='Z') c+=32;
    if(ext==".xlsx")return openWorkbook(path);
    if(ext!=".csv") throw std::invalid_argument(tr("Unsupported file format"));
    if(std::filesystem::file_size(path)>16*1024*1024) throw std::invalid_argument(tr("File too large"));
    std::ifstream in(path,std::ios::binary);
    if(!in) throw std::runtime_error(tr("Cannot open file"));
    ImportTable table{path.filename().string(),{}};
    std::string line;
    while(std::getline(in,line)) {
        if(!line.empty() && line.back()=='\r') line.pop_back();
        if(table.rows.empty() && line.starts_with("\xef\xbb\xbf")) line.erase(0,3);
        try {table.rows.push_back(CsvStorage::parseRow(line));}
        catch(const std::exception& e) {throw std::invalid_argument(std::to_string(table.rows.size()+1)+": "+e.what());}
        if(table.rows.size()>100000 || table.rows.back().size()>256) throw std::invalid_argument(tr("File too large"));
    }
    if(in.bad() || table.rows.empty()) throw std::runtime_error(tr("Empty or unreadable table"));
    return {std::move(table)};
}

ColumnMap matchHeaders(const TableRow& header) {
    static const std::array<TableRow,fieldCount> names{{
        {"ticker","symbol","종목코드","종목명","티커"},{"quantity","qty","shares","보유수량","수량","잔고수량"},
        {"averagecost","avgcost","매입단가","평균매수가","평균단가"},{"price","close","currentprice","현재가","종가"},
        {"assetclass","category","자산군","자산분류"},{"date","날짜","일자","거래일"}
    }};
    ColumnMap result;result.fill(-1);
    for(std::size_t col=0;col<header.size();++col) {
        auto key=trim(header[col]);
        std::erase_if(key,[](char c){return c==' ' || c=='_';});
        for(auto& c:key) if(c>='A' && c<='Z') c+=32;
        for(std::size_t f=0;f<names.size();++f)
            if(result[f]<0 && std::find(names[f].begin(),names[f].end(),key)!=names[f].end()) result[f]=static_cast<int>(col);
    }
    return result;
}

ImportedData previewTable(const ImportTable& table,std::size_t header,const ColumnMap& cols,ImportKind kind,
    const std::string& snapshot,const Portfolio& portfolio,const std::vector<PriceSeries>& history,
    const std::vector<std::string>& overrides) {
    using F=ImportField;
    if(header>=table.rows.size()) throw std::invalid_argument(tr("Select header row"));
    ImportedData next;
    const bool holdings=kind==ImportKind::Holdings;
    std::map<std::string,std::map<std::string,double>> merged;
    if(!holdings) {
        next.portfolio=portfolio;
        for(const auto& s:history) for(const auto& p:s.points()) merged[s.ticker()][p.date]=p.close;
    }
    std::set<std::pair<std::string,std::string>> seen;
    for(std::size_t r=header+1;r<table.rows.size();++r) {
        const auto& row=table.rows[r];
        if(std::all_of(row.begin(),row.end(),[](const auto& s){return trim(s).empty();})) continue;
        auto get=[&](F f) {
            const int col=cols[static_cast<unsigned>(f)];
            if(col>=0 && static_cast<std::size_t>(col)<row.size() && row[col]=="#XLSX_ERROR")
                throw std::invalid_argument(tr("Cell error or missing formula result"));
            return col>=0 && static_cast<std::size_t>(col)<row.size() ? trim(row[col]) : std::string{};
        };
        try {
            const auto ticker=get(F::Ticker);
            auto validateCsvText=[&](F field,const std::string& value) {
                if(value.find_first_of("\r\n")!=value.npos || value.find('\0')!=value.npos)
                    throw std::invalid_argument(tr("Column ")+std::to_string(cols[static_cast<unsigned>(field)]+1)+
                        ": "+tr("Cannot serialize multiline or NUL-containing field"));
            };
            validateCsvText(F::Ticker,ticker);
            auto price=r<overrides.size() && !overrides[r].empty() ? overrides[r] : get(F::Price);
            if(price.empty()) throw std::invalid_argument(tr("Enter missing close"));
            const std::string day=holdings ? snapshot : get(F::Date);
            PriceSeries checked(ticker,{{day,numeric(price)}});
            if(!seen.emplace(ticker,day).second) throw std::invalid_argument(tr("Duplicate ticker and date"));
            if(holdings) {
                auto category=get(F::Category);
                validateCsvText(F::Category,category);
                next.portfolio.add({ticker,numeric(get(F::Quantity)),numeric(get(F::Cost)),std::move(category)});
            }
            merged[ticker][day]=checked.at(0).close;
        } catch(const std::exception& e) {throw std::invalid_argument(table.name+" #"+std::to_string(r+1)+"  "+localizedStatus(e.what()));}
    }
    if(seen.empty()) throw std::invalid_argument(tr("Empty or unreadable table"));
    for(const auto& [ticker,values]:merged) {
        PriceSeries series(ticker);
        for(const auto& [date,close]:values) series.append({date,close});
        next.history.push_back(std::move(series));
    }
    if(!next.portfolio.empty() && next.portfolio.valueSeries(next.history).empty())
        throw std::invalid_argument(tr("No common historical dates for holdings"));
    return next;
}
}
