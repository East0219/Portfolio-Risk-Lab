#include "LinearRiskCalculator.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>

namespace {
int checks = 0;
void check(bool ok) { ++checks; if (!ok) throw std::runtime_error("Linear risk assertion failed"); }
void near(double a, double b) { check(std::abs(a-b) <= 1e-12 * (1 + std::abs(b))); }
template<class E, class F> void rejects(F action) {
    ++checks;
    try { action(); } catch (const E&) { return; }
    throw std::runtime_error("Expected linear risk exception");
}
// Independent quadratic oracle: enumerate every chronologically valid pair.
risktree::RiskResult oracle(const std::vector<double>& a, std::size_t begin, std::size_t end) {
    risktree::RiskResult r{a[begin], a[begin], 0, begin, begin, begin, begin};
    for (std::size_t i = begin; i < end; ++i) {
        if (a[i] > r.maxPrice) { r.maxPrice = a[i]; r.maxIndex = i; }
        if (a[i] < r.minPrice) { r.minPrice = a[i]; r.minIndex = i; }
        for (std::size_t j = i + 1; j < end; ++j) {
            const double d = a[j] < a[i] ? 1 - a[j]/a[i] : 0;
            if (d > r.maxDrawdown) { r.maxDrawdown = d; r.drawdownPeakIndex = i; r.drawdownTroughIndex = j; }
        }
    }
    return r;
}
void compare(const risktree::RiskResult& a, const risktree::RiskResult& b) {
    near(a.maxPrice, b.maxPrice); near(a.minPrice, b.minPrice); near(a.maxDrawdown, b.maxDrawdown);
    check(a.maxIndex == b.maxIndex && a.minIndex == b.minIndex);
    check(a.drawdownPeakIndex == b.drawdownPeakIndex && a.drawdownTroughIndex == b.drawdownTroughIndex);
}
}
void runLinearRiskTests() {
    using namespace risktree;
    LinearRiskCalculator empty;
    check(empty.empty() && empty.size() == 0 && !empty.query(0,0));
    rejects<std::out_of_range>([&] { (void)empty.at(0); });
    rejects<std::out_of_range>([&] { empty.update(0,1); });
    rejects<std::out_of_range>([&] { (void)empty.query(0,1); });
    for (const std::vector<double>& values : {std::vector<double>{10}, {7,7,7}, {1,2,3,4},
            {100,80,60,40}, {100,50,120,90}, {50,100,80}, {100,50,100,50}, {100,50,200,100}}) {
        LinearRiskCalculator calc(values);
        check(calc.size() == values.size() && !calc.empty());
        for (std::size_t begin = 0; begin <= values.size(); ++begin) {
            check(!calc.query(begin,begin));
            for (std::size_t end = begin+1; end <= values.size(); ++end)
                compare(*calc.query(begin,end), oracle(values,begin,end));
        }
    }
    LinearRiskCalculator example(std::vector<double>{100,50,120,90});
    const auto risk = *example.query(0,4);
    near(risk.maxDrawdown, 0.5);
    check(risk.drawdownPeakIndex == 0 && risk.drawdownTroughIndex == 1);
    check(risk.maxIndex == 2 && risk.minIndex == 1);
    compare(*example.query(2,4), RiskResult{120,90,0.25,2,3,2,3});
    LinearRiskCalculator counterexample(std::vector<double>{50,100,80});
    near(counterexample.query(0,3)->maxDrawdown, 0.2);
    const double nextPeak = std::nextafter(100.0, std::numeric_limits<double>::infinity());
    const double nextTrough = std::nextafter(1.0, std::numeric_limits<double>::infinity());
    check(1.0 - 1.0 / 100.0 == 1.0 - 1.0 / nextPeak);
    const std::vector<double> rounded{100.0, nextPeak, 1.0};
    compare(*LinearRiskCalculator(rounded).query(0,3), oracle(rounded,0,3));
    check(LinearRiskCalculator(rounded).query(0,3)->drawdownPeakIndex == 0);
    // Include nonzero query offsets, rounded trough ties, repeated peaks and MDD=1.
    for (const std::vector<double>& data : {rounded,
            std::vector<double>{500,100,nextPeak,1,nextTrough,1},
            {100,nextPeak,nextTrough,1}, {100,100,nextPeak,1,1},
            {1,100,nextPeak,std::numeric_limits<double>::denorm_min()}}) {
        LinearRiskCalculator roundedCalc(data);
        for (std::size_t begin = 0; begin < data.size(); ++begin)
            for (std::size_t end = begin+1; end <= data.size(); ++end)
                compare(*roundedCalc.query(begin,end),oracle(data,begin,end));
    }
    rejects<std::invalid_argument>([&] { (void)example.query(3,2); });
    rejects<std::out_of_range>([&] { (void)example.query(4,5); });
    rejects<std::out_of_range>([&] { (void)example.at(4); });
    for (double bad : {0.0,-1.0,std::numeric_limits<double>::infinity(),
                       -std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        rejects<std::invalid_argument>([&] { LinearRiskCalculator invalid(std::vector<double>{1,bad}); });
        rejects<std::invalid_argument>([&] { example.update(0,bad); });
        near(example.at(0),100);
    }
    example.update(1,80);
    near(example.at(1),80);
    near(example.query(0,4)->maxDrawdown,0.25);
    const auto series = PriceSeries::synthetic("DEMO", "2024-01-01", 10);
    LinearRiskCalculator snapshot(series);
    near(snapshot.at(0),100);
    check(snapshot.query(0,10)->maxIndex < series.size());
    LinearRiskCalculator extremes(std::vector<double>{std::numeric_limits<double>::denorm_min(),
        std::numeric_limits<double>::max(), std::numeric_limits<double>::denorm_min()});
    near(extremes.query(0,3)->maxDrawdown,1);
    check(std::isfinite(extremes.query(0,2)->maxDrawdown));
    std::mt19937 rng(42);
    std::vector<double> values(16);
    for (auto& value : values) value = 1 + rng()%1000;
    LinearRiskCalculator calc(values);
    for (unsigned step = 0; step < 100; ++step) {
        const std::size_t index = rng()%values.size();
        values[index] = 1 + rng()%1000;
        calc.update(index,values[index]);
        for (std::size_t begin = 0; begin < values.size(); ++begin)
            for (std::size_t end = begin+1; end <= values.size(); ++end)
                compare(*calc.query(begin,end),oracle(values,begin,end));
    }
    // Neighboring floating-point values exercise ties absent from integer prices.
    const std::vector<double> fractional{1,nextTrough,100,nextPeak,
        std::nextafter(nextPeak, std::numeric_limits<double>::infinity())};
    for (unsigned step = 0; step < 100; ++step) {
        const std::size_t index = rng()%values.size();
        values[index] = fractional[rng()%fractional.size()];
        calc.update(index, values[index]);
        for (std::size_t begin = 0; begin < values.size(); ++begin)
            for (std::size_t end = begin+1; end <= values.size(); ++end)
                compare(*calc.query(begin,end),oracle(values,begin,end));
    }
    std::cout << "LinearRiskCalculator: " << checks << " checks passed.\n";
}
