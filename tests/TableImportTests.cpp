#include "TableImport.hpp"
#include <iostream>
#include <stdexcept>
using namespace risktree;
void runTableImportTests() {
    int checks=0;
    auto check=[&](bool ok){if(!ok)throw std::runtime_error("Import test "+std::to_string(checks+1));++checks;};
    auto table=openTables("data/example_broker.csv").at(0);
    auto columns=matchHeaders(table.rows.front());
    auto holdings=[&](const std::vector<std::string>& prices={}) {
        return previewTable(table,0,columns,ImportKind::Holdings,"2026-03-01",{},{},prices);
    };
    auto data=holdings();
    check(data.portfolio.at(0).ticker=="005930");
    check(data.portfolio.valueSeries(data.history).at(0).close==140540);
    table.rows[1][3]="";
    try{holdings();check(false);}catch(const std::invalid_argument& e){check(std::string(e.what()).find("#2")!=std::string::npos);}
    check(holdings({"","77"}).history.front().at(0).close==77);
    table.rows[1][3]="70,00";
    try{holdings();check(false);}catch(const std::invalid_argument&){check(true);}
    ImportTable prices{"Prices",{{"date","close","ticker"},{"2026-03-01","75","005930"},{"2026-03-02","190","AAPL"}}};
    auto merged=previewTable(prices,0,matchHeaders(prices.rows[0]),ImportKind::History,"",data.portfolio,data.history);
    check(merged.history[1].size()==2 && merged.history[0].at(0).close==75);
    check(data.history[0].at(0).close==70000);
    std::cout<<"TableImport: "<<checks<<" checks passed.\n";
}
