#include "Language.hpp"
#include "PriceSeries.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

void runPortfolioTests();
void runTableImportTests();
void runCsvTests();
void runLinearRiskTests();
void runSegmentTreeTests();
void runRiskAnalyzerTests();
void runScenarioTests();
void runScenarioComparatorTests();
void runBenchmarkTests();
void runAppControllerTests();
void runPortfolioScreenTests();
void runHistoricalScreenTests();
void runDashboardTests();
void runLanguageTests();
void runWhatIfScreenTests();
void runComparisonScreenTests();

namespace {
int checks = 0;
void check(bool condition, const char* message) {
    ++checks;
    if (!condition) throw std::runtime_error(message);
}
template<class Exception, class Function>
void rejects(Function function, const char* message) {
    ++checks;
    try { function(); }
    catch (const Exception&) { return; }
    throw std::runtime_error(message);
}
} // namespace

int main() {
    using risktree::PriceSeries;
    try {
        PriceSeries empty;
        check(empty.empty() && empty.size() == 0, "default empty series");
        check(!empty.findDate("2024-01-01"), "empty lookup");
        const auto noDates = empty.dateRange("2024-01-01", "2024-12-31");
        check(noDates.begin == 0 && noDates.end == 0, "empty date range");
        rejects<std::out_of_range>([&] { (void)empty.at(0); }, "empty index");
        rejects<std::invalid_argument>([] { PriceSeries bad{" \t"}; }, "blank ticker");

        PriceSeries prices{"DEMO", {{"2024-02-28", 100}, {"2024-02-29", 90},
                                     {"2024-03-02", 110}}};
        check(prices.ticker() == "DEMO" && prices.size() == 3, "construction");
        check(prices.at(0).close == 100 && prices.at(2).close == 110, "boundary indices");
        check(prices.points().size() == prices.size(), "read-only data access");
        check(prices.findDate("2024-02-29") == 1, "exact date lookup");
        check(!prices.findDate("2024-03-01"), "missing date lookup");
        check(!prices.findDate("2023-01-01") && !prices.findDate("2025-01-01"),
              "lookup outside series");
        const auto partial = prices.dateRange("2024-02-29", "2024-03-01");
        check(partial.begin == 1 && partial.end == 2, "inclusive bounds with gap");
        const auto all = prices.dateRange("2020-01-01", "2030-01-01");
        check(all.begin == 0 && all.end == 3, "range containing all dates");
        const auto single = prices.dateRange("2024-02-29", "2024-02-29");
        check(single.begin == 1 && single.end == 2, "single date range");
        const auto gap = prices.dateRange("2024-03-01", "2024-03-01");
        check(gap.begin == 2 && gap.end == 2, "range without observations");
        const auto after = prices.dateRange("2025-01-01", "2025-01-02");
        check(after.begin == 3 && after.end == 3, "range after observations");
        rejects<std::invalid_argument>([&] {
            (void)prices.dateRange("2024-03-01", "2024-02-29");
        }, "reversed bounds");
        rejects<std::out_of_range>([&] { (void)prices.at(3); }, "index at size");
        rejects<std::out_of_range>([&] { prices.updateClose(3, 50); }, "update index");
        prices.updateClose(1, 95);
        check(prices.at(1).close == 95, "valid price update");

        for (const auto& date : {"2023-02-29", "1900-02-29", "2024-04-31",
                                 "2024-00-01", "2024-13-01", "2024-01-00",
                                 "0000-01-01", "2024-2-01", "abcd-01-01", ""}) {
            rejects<std::invalid_argument>([&] { (void)prices.findDate(date); }, "invalid date lookup");
            rejects<std::invalid_argument>([&] { prices.append({date, 100}); }, "invalid append date");
        }
        for (double price : {0.0, -1.0, std::numeric_limits<double>::infinity(),
                             -std::numeric_limits<double>::infinity(),
                             std::numeric_limits<double>::quiet_NaN()}) {
            rejects<std::invalid_argument>([&] { prices.append({"2024-03-03", price}); }, "bad append price");
            rejects<std::invalid_argument>([&] { prices.updateClose(1, price); }, "bad update price");
        }
        rejects<std::invalid_argument>([&] { prices.append({"2024-03-02", 50}); }, "duplicate date");
        rejects<std::invalid_argument>([&] { prices.append({"2024-02-27", 50}); }, "descending append");
        rejects<std::invalid_argument>([] {
            PriceSeries bad{"BAD", {{"2024-03-02", 1}, {"2024-03-01", 2}}};
        }, "unsorted constructor input");
        check(prices.size() == 3 && prices.at(1).close == 95, "failed edits preserve state");
        prices.append({"2024-03-03", 120});
        check(prices.size() == 4, "valid append");

        const auto a = PriceSeries::synthetic("EXAMPLE", "2024-02-28", 400, 100, 42);
        const auto b = PriceSeries::synthetic("EXAMPLE", "2024-02-28", 400, 100, 42);
        const auto c = PriceSeries::synthetic("EXAMPLE", "2024-02-28", 400, 100, 43);
        check(a.at(0).close == 100 && a.at(1).date == "2024-02-29"
              && a.at(2).date == "2024-03-01", "synthetic start and leap day");
        check(a.at(1).close != c.at(1).close, "seed affects series");
        for (std::size_t i = 0; i < a.size(); ++i) {
            check(a.at(i).date == b.at(i).date && a.at(i).close == b.at(i).close,
                  "repeatable synthetic data");
            check(std::isfinite(a.at(i).close) && a.at(i).close > 0, "positive synthetic price");
            check(a.findDate(a.at(i).date) == i, "binary lookup against known index");
            if (i) check(a.at(i-1).date < a.at(i).date, "synthetic chronological order");
        }
        check(PriceSeries::synthetic("EXAMPLE", "2000-02-29", 0).empty(), "zero samples");
        check(PriceSeries::synthetic("EXAMPLE", "9999-12-31", 1).size() == 1, "last supported date");
        rejects<std::invalid_argument>([] {
            (void)PriceSeries::synthetic("X", "9999-12-31", 2);
        }, "date overflow");
        rejects<std::invalid_argument>([] {
            (void)PriceSeries::synthetic("X", "2024-01-01", 1, 0);
        }, "synthetic invalid initial price");
        std::cout << "PriceSeries: " << checks << " checks passed.\n"
                  << "Core and app routing tests follow; detailed screen features remain separate.\n";
        runLanguageTests();
        risktree::setLanguage(risktree::Language::English);
        runTableImportTests();
        runPortfolioTests();
        runCsvTests();
        runLinearRiskTests();
        runSegmentTreeTests();
        runRiskAnalyzerTests();
        runScenarioTests();
        runScenarioComparatorTests();
        runBenchmarkTests();
        runAppControllerTests();
        runPortfolioScreenTests();
        runHistoricalScreenTests();
        runDashboardTests();
        runWhatIfScreenTests();
        runComparisonScreenTests();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Test failure: " << error.what() << '\n';
        return 1;
    }
}
