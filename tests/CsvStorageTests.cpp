#include "CsvStorage.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
int checks = 0;
void check(bool ok) { ++checks; if (!ok) throw std::runtime_error("CSV assertion failed"); }
template<class F> void rejects(F action) {
    ++checks;
    try { action(); } catch (const risktree::CsvError&) { return; }
    throw std::runtime_error("Expected CsvError");
}
}
void runCsvTests() {
    using namespace risktree;
    const auto portfolioText = "ticker,quantity,average_cost\n\"A,\"\"B\",2.5,0\nC,3,4.123456789012345\n";
    std::istringstream input(portfolioText);
    auto portfolio = CsvStorage::readPortfolio(input);
    check(portfolio.at(0).ticker == "A,\"B" && portfolio.at(0).quantity == 2.5);
    std::ostringstream output;
    CsvStorage::writePortfolio(output, portfolio);
    std::istringstream restoredInput(output.str());
    const auto restored = CsvStorage::readPortfolio(restoredInput);
    check(restored.at(1).averageCost == portfolio.at(1).averageCost);
    check(restored.at(0).ticker == portfolio.at(0).ticker);
    std::istringstream bom("\xEF\xBB\xBFticker,quantity,average_cost\r\n\r\nA,2,3\r\n");
    check(CsvStorage::readPortfolio(bom).size() == 1);
    std::istringstream prices("date,ticker,close\n2024-02-28,A,1.2345678901234567\n2024-02-28,B,3\n2024-02-29,A,2\n");
    const auto series = CsvStorage::readPrices(prices);
    check(series.size() == 2 && series[0].size() == 2);
    std::ostringstream priceOutput;
    CsvStorage::writePrices(priceOutput, series);
    std::istringstream priceRestore(priceOutput.str());
    const auto pricesAgain = CsvStorage::readPrices(priceRestore);
    check(pricesAgain[0].at(0).close == series[0].at(0).close);
    check(pricesAgain[1].ticker() == "B");
    for (const auto& text : {"", "\n", "wrong,header\n", "ticker,quantity,average_cost\nA,1\n",
            "ticker,quantity,average_cost\nA,1,2,3\n", "ticker,quantity,average_cost\nA,nan,2\n",
            "ticker,quantity,average_cost\nA,inf,2\n", "ticker,quantity,average_cost\nA,0,2\n",
            "ticker,quantity,average_cost\nA,1,-2\n", "ticker,quantity,average_cost\nA,1x,2\n",
            "ticker,quantity,average_cost\nA,1e999,2\n", "ticker,quantity,average_cost\nA, 1,2\n",
            "ticker,quantity,average_cost\nA,1,2\nA,3,4\n",
            "ticker,quantity,average_cost\n\"A,1,2\n", "ticker,quantity,average_cost\n\"A\"x,1,2\n",
            "ticker,quantity,average_cost\nA\"B,1,2\n", "ticker,quantity,average_cost\n,1,2\n"}) {
        rejects([&] { std::istringstream bad(text); (void)CsvStorage::readPortfolio(bad, "bad.csv"); });
    }
    for (const auto& text : {"date,ticker,close\n2023-02-29,A,1\n",
            "date,ticker,close\n2024-01-01,A,0\n",
            "date,ticker,close\n2024-01-01,A,1\n2024-01-01,A,2\n",
            "date,ticker,close\n2024-01-02,A,1\n2024-01-01,A,2\n"}) {
        rejects([&] { std::istringstream bad(text); (void)CsvStorage::readPrices(bad); });
    }
    try {
        std::istringstream bad("ticker,quantity,average_cost\n\nA,0,1\n");
        portfolio = CsvStorage::readPortfolio(bad, "broken.csv");
        check(false);
    } catch (const CsvError& error) {
        check(std::string(error.what()).find("broken.csv:3:") != std::string::npos);
    }
    check(portfolio.size() == 2); // Failed load did not replace caller state.
    std::istringstream headerOnly("ticker,quantity,average_cost\n");
    check(CsvStorage::readPortfolio(headerOnly).empty());
    check(portfolio.at(0).assetClass.empty());
    Portfolio classified;
    classified.add({"FUND", 2, 10, "Bond, short term"});
    std::ostringstream classifiedCsv;
    CsvStorage::writePortfolio(classifiedCsv, classified);
    std::istringstream classifiedInput(classifiedCsv.str());
    check(CsvStorage::readPortfolio(classifiedInput).at(0).assetClass == "Bond, short term");
    std::ostringstream emptyPrices;
    CsvStorage::writePrices(emptyPrices, {});
    std::istringstream emptyRestore(emptyPrices.str());
    check(CsvStorage::readPrices(emptyRestore).empty());
    rejects([&] { std::ostringstream out; CsvStorage::writePrices(out, {PriceSeries{"A"}}); });
    rejects([&] { std::ostringstream out; CsvStorage::writePrices(out, {series[0], series[0]}); });
    rejects([&] { std::ostringstream out; out.setstate(std::ios::badbit); CsvStorage::writePortfolio(out, portfolio); });
    rejects([&] { std::istringstream in; in.setstate(std::ios::badbit); (void)CsvStorage::readPrices(in); });
    rejects([&] { (void)CsvStorage::loadPrices("build/csv_missing_directory/file.csv"); });
    rejects([&] { CsvStorage::savePortfolio("build/csv_missing_directory/file.csv", portfolio); });
    // Unique test directory, automatically removed even if a test throws.
    struct Temp {
        std::filesystem::path path;
        ~Temp() { std::error_code ec; std::filesystem::remove_all(path, ec); }
    };
    auto root = std::filesystem::temp_directory_path();
    std::filesystem::path dir;
    for (unsigned i = 0; ; ++i) {
        dir = root / ("risktree-csv-tests-" + std::to_string(i));
        if (std::filesystem::create_directory(dir)) break;
    }
    Temp cleanup{dir};
    CsvStorage::savePortfolio(dir / "holdings.csv", portfolio);
    check(CsvStorage::loadPortfolio(dir / "holdings.csv").at(0).ticker == portfolio.at(0).ticker);
    CsvStorage::savePrices(dir / "prices.csv", series);
    check(CsvStorage::loadPrices(dir / "prices.csv")[0].at(0).close == series[0].at(0).close);
    rejects([&] { CsvStorage::savePrices(dir / "prices.csv", {PriceSeries{"A"}}); });
    check(CsvStorage::loadPrices(dir / "prices.csv").size() == 2);
    const auto base = std::filesystem::exists("data/sample_prices.csv") ? std::filesystem::path{"."} : std::filesystem::path{".."};
    const auto sample = CsvStorage::loadPortfolio(base / "data/sample_portfolio.csv");
    const auto samplePrices = CsvStorage::loadPrices(base / "data/sample_prices.csv");
    check(sample.size() == 3 && samplePrices.size() == 3);
    check(sample.valueSeries(samplePrices).back().close == 2905);
    std::cout << "CsvStorage: " << checks << " checks passed.\n";
}
