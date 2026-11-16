#include "Portfolio.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
int checks = 0;
void check(bool value, const char* message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
void near(double actual, double expected, const char* message) {
    check(std::abs(actual - expected) <= 1e-10 * (1 + std::abs(expected)), message);
}
template<class Exception, class Function>
void rejects(Function function, const char* message) {
    ++checks;
    try { function(); }
    catch (const Exception&) { return; }
    throw std::runtime_error(message);
}
}

void runPortfolioTests() {
    using namespace risktree;
    Portfolio empty;
    check(empty.empty() && empty.size() == 0 && !empty.find("A"), "empty holdings");
    const auto zero = empty.evaluate({});
    check(zero.totalValue == 0 && zero.totalCost == 0 && !zero.returnRate, "empty evaluation");
    check(empty.valueSeries({}).empty(), "empty history");
    rejects<std::out_of_range>([&] { (void)empty.at(0); }, "empty position index");

    Portfolio portfolio{{{"A", 10, 90}, {"B", 5, 180}, {"C", 20, 45}}};
    const auto valuation = portfolio.evaluate({{"C", 49}, {"A", 95}, {"B", 195}, {"OTHER", 10}});
    near(valuation.totalCost, 2700, "sample total cost");
    near(valuation.totalValue, 2905, "sample total value");
    near(valuation.profitLoss, 205, "sample total profit");
    near(*valuation.returnRate, 205.0 / 2700, "sample return");
    near(valuation.positions[0].profitLoss, 50, "A contribution");
    near(valuation.positions[1].profitLoss, 75, "B contribution");
    near(valuation.positions[2].profitLoss, 80, "C contribution");
    double valueSum = 0, profitSum = 0, weightSum = 0, contributionSum = 0;
    for (const auto& position : valuation.positions) {
        valueSum += position.marketValue;
        profitSum += position.profitLoss;
        weightSum += position.weight;
        contributionSum += *position.returnContribution;
    }
    near(valueSum, valuation.totalValue, "positions sum to total");
    near(profitSum, valuation.profitLoss, "profits sum to total");
    near(weightSum, 1, "weights sum to one");
    near(contributionSum, *valuation.returnRate, "return contributions sum to total return");
    check(portfolio.find("B") == 1 && portfolio.positions().size() == 3, "lookup");
    rejects<std::out_of_range>([&] { (void)portfolio.at(3); }, "index boundary");
    rejects<std::invalid_argument>([&] { portfolio.add({"A", 1, 1}); }, "duplicate holding");
    rejects<std::invalid_argument>([&] { portfolio.update("A", {"B", 1, 1}); }, "duplicate rename");
    rejects<std::out_of_range>([&] { portfolio.update("MISSING", {"D", 1, 1}); }, "unknown update");
    rejects<std::out_of_range>([&] { portfolio.remove("MISSING"); }, "unknown remove");
    for (double invalid : {0.0, -1.0, std::numeric_limits<double>::infinity(),
                           std::numeric_limits<double>::quiet_NaN()}) {
        rejects<std::invalid_argument>([&] { portfolio.add({"D", invalid, 1}); }, "invalid quantity");
        rejects<std::invalid_argument>([&] { portfolio.update("A", {"A", invalid, 1}); }, "invalid update");
        rejects<std::invalid_argument>([&] { (void)empty.evaluate({{"A", invalid}}); }, "invalid price");
    }
    for (double invalid : {-1.0, std::numeric_limits<double>::infinity(),
                           std::numeric_limits<double>::quiet_NaN()}) {
        rejects<std::invalid_argument>([&] { portfolio.add({"D", 1, invalid}); }, "invalid average cost");
    }
    rejects<std::invalid_argument>([&] { portfolio.add({" \t", 1, 1}); }, "blank ticker");
    rejects<std::invalid_argument>([&] { (void)portfolio.evaluate({{"A", 10}}); }, "missing quote");
    rejects<std::invalid_argument>([&] { (void)empty.evaluate({{"A", 1}, {"A", 2}}); }, "duplicate quotes");
    rejects<std::invalid_argument>([] { Portfolio bad{{{"A", 1, 1}, {"A", 2, 2}}}; }, "duplicate constructor");
    check(portfolio.size() == 3 && portfolio.at(0).quantity == 10, "failed mutations preserve state");
    portfolio.update("A", {"D", 2, 50});
    check(!portfolio.find("A") && portfolio.find("D") == 0, "rename holding");
    portfolio.remove("B");
    portfolio.add({"E", 1.5, 2.5});
    check(portfolio.size() == 3 && portfolio.at(1).ticker == "C", "remove preserves remaining order");
    Portfolio gifted{{{"G", 2, 0}}};
    const auto giftValue = gifted.evaluate({{"G", 10}});
    check(!giftValue.returnRate && !giftValue.positions[0].returnRate &&
          !giftValue.positions[0].returnContribution, "zero cost return undefined");
    near(giftValue.profitLoss, 20, "zero cost profit");
    Portfolio mixed{{{"G", 1, 0}, {"P", 1, 10}}};
    const auto mixedValue = mixed.evaluate({{"G", 5}, {"P", 5}});
    near(*mixedValue.returnRate, 0, "mixed cost return");
    near(*mixedValue.positions[0].returnContribution, 0.5, "gift contribution");
    near(*mixedValue.positions[1].returnRate, -0.5, "negative return");

    Portfolio history{{{"A", 2, 10}, {"B", 3, 20}}};
    const PriceSeries a{"A", {{"2024-01-01", 10}, {"2024-01-02", 12}, {"2024-01-04", 8}}};
    const PriceSeries b{"B", {{"2024-01-02", 20}, {"2024-01-03", 30}, {"2024-01-04", 10}}};
    const auto path = history.valueSeries({b, a});
    check(path.size() == 2 && path[0].date == "2024-01-02" && path[1].date == "2024-01-04",
          "history date intersection");
    near(path[0].close, 84, "history first value");
    near(path[1].close, 46, "history final value");
    history.update("A", {"A", 2, 999});
    near(history.valueSeries({a, b})[0].close, 84, "history independent of average cost");
    check(history.valueSeries({a, PriceSeries{"B"}}).empty(), "empty held series");
    check(history.valueSeries({a, PriceSeries{"B", {{"2025-01-01", 10}}}}).empty(), "disjoint dates");
    rejects<std::invalid_argument>([&] { (void)history.valueSeries({a}); }, "missing held series");
    rejects<std::invalid_argument>([&] { (void)history.valueSeries({a, b, a}); }, "duplicate series");
    Portfolio onlyA{{{"A", 2, 10}}};
    check(onlyA.valueSeries({a, b}).size() == a.size(), "unused series ignored");
    onlyA.remove("A");
    check(onlyA.empty(), "remove last holding");

    const double max = std::numeric_limits<double>::max();
    Portfolio huge{{{"A", max, 1}}};
    rejects<std::overflow_error>([&] { (void)huge.evaluate({{"A", 2}}); }, "value overflow");
    rejects<std::overflow_error>([&] {
        (void)huge.valueSeries({PriceSeries{"A", {{"2024-01-01", 2}}}});
    }, "history overflow");
    Portfolio sumOverflow{{{"A", 1, 0}, {"B", 1, 0}}};
    rejects<std::overflow_error>([&] { (void)sumOverflow.evaluate({{"A", max}, {"B", max}}); }, "sum overflow");
    Portfolio tiny{{{"A", std::numeric_limits<double>::denorm_min(), 0}}};
    rejects<std::overflow_error>([&] { (void)tiny.evaluate({{"A", 0.1}}); }, "value underflow");

    // Independently compute value at every common date and compare to quote valuation.
    const auto sa = PriceSeries::synthetic("A", "2024-01-01", 120, 100, 17);
    const auto sb = PriceSeries::synthetic("B", "2024-01-01", 120, 50, 29);
    const auto generated = history.valueSeries({sa, sb});
    check(generated.size() == 120, "generated history length");
    for (std::size_t i = 0; i < generated.size(); ++i) {
        const double expected = 2 * sa.at(i).close + 3 * sb.at(i).close;
        near(generated[i].close, expected, "generated weighted sum");
        near(history.evaluate({{"A", sa.at(i).close}, {"B", sb.at(i).close}}).totalValue,
             expected, "history and snapshot agree");
    }
    std::cout << "Portfolio: " << checks << " checks passed.\n";
}