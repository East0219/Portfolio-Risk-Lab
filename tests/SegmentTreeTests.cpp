#include "SegmentTree.hpp"
#include "LinearRiskCalculator.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
namespace {
int checks = 0;
void check(bool ok) { ++checks; if (!ok) throw std::runtime_error("SegmentTree assertion failed"); }
template<class E, class F> void rejects(F action) {
    ++checks; try { action(); } catch (const E&) { return; }
    throw std::runtime_error("Expected SegmentTree exception");
}
void compare(const risktree::SegmentTree& tree, const risktree::LinearRiskCalculator& linear,
             std::size_t begin, std::size_t end) {
    const auto a = tree.query(begin,end), b = linear.query(begin,end);
    check(a.has_value() == b.has_value());
    if (!a) return;
    check(a->maxPrice == b->maxPrice && a->minPrice == b->minPrice && a->maxDrawdown == b->maxDrawdown);
    check(a->maxIndex == b->maxIndex && a->minIndex == b->minIndex);
    check(a->drawdownPeakIndex == b->drawdownPeakIndex && a->drawdownTroughIndex == b->drawdownTroughIndex);
    check(a->drawdownPeakIndex <= a->drawdownTroughIndex && a->drawdownTroughIndex < end);
}
void allRanges(const risktree::SegmentTree& tree, const risktree::LinearRiskCalculator& linear) {
    for (std::size_t begin=0; begin<=tree.size(); ++begin)
        for (std::size_t end=begin; end<=tree.size(); ++end) compare(tree,linear,begin,end);
}
}
void runSegmentTreeTests() {
    using namespace risktree;
    SegmentTree empty;
    check(empty.empty() && empty.size()==0 && !empty.query(0,0));
    rejects<std::out_of_range>([&] { (void)empty.at(0); });
    rejects<std::out_of_range>([&] { empty.update(0,1); });
    rejects<std::out_of_range>([&] { (void)empty.query(0,1); });
    const double neighbor = std::nextafter(100.0,std::numeric_limits<double>::infinity());
    const double tiny = std::numeric_limits<double>::denorm_min();
    for (const auto& data : {std::vector<double>{}, {5}, {7,7,7}, {1,2,3,4}, {100,80,60,40},
            {100,50,120,90}, {50,100,80}, {100,neighbor,1}, {200,100,neighbor,1,1},
            {100,50,100,50}, {tiny,std::numeric_limits<double>::max(),tiny},
            {1,2,3,4,5,6,7,8,9}}) {
        SegmentTree tree(data); LinearRiskCalculator linear(data);
        check(tree.size()==data.size());
        allRanges(tree,linear);
    }
    SegmentTree rounded(std::vector<double>{100,neighbor,1});
    check(rounded.query(0,3)->drawdownPeakIndex==0);
    rejects<std::invalid_argument>([&] { (void)rounded.query(2,1); });
    rejects<std::out_of_range>([&] { (void)rounded.query(3,4); });
    rejects<std::out_of_range>([&] { (void)rounded.at(3); });
    rejects<std::out_of_range>([&] { rounded.update(3,1); });
    for (double bad : {0.0,-1.0,std::numeric_limits<double>::infinity(),
                        -std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}) {
        rejects<std::invalid_argument>([&] { SegmentTree tree(std::vector<double>{1,bad}); });
        rejects<std::invalid_argument>([&] { rounded.update(1,bad); });
        check(rounded.at(1)==neighbor && rounded.query(0,3)->drawdownPeakIndex==0);
    }
    auto series = PriceSeries::synthetic("DEMO","2024-01-01",33);
    SegmentTree fromSeries(series); LinearRiskCalculator fromSeriesLinear(series);
    allRanges(fromSeries,fromSeriesLinear);
    std::mt19937 rng(2026);
    std::vector<double> data(65);
    for (auto& value : data) value = 1 + rng()%10000;
    SegmentTree tree(data); LinearRiskCalculator linear(data);
    const std::vector<double> fractional{1,std::nextafter(1.0,2.0),100,neighbor,tiny,
        std::numeric_limits<double>::max()};
    for (unsigned step=0; step<10000; ++step) {
        const std::size_t index = rng()%data.size();
        const double value = step%2 ? fractional[rng()%fractional.size()] : 1 + rng()%10000;
        tree.update(index,value); linear.update(index,value);
        check(tree.at(index)==linear.at(index));
        std::size_t begin = rng()%(data.size()+1), end = rng()%(data.size()+1);
        if (begin>end) { const auto tmp=begin; begin=end; end=tmp; }
        compare(tree,linear,begin,end);
        compare(tree,linear,0,data.size());
        if (step%1000==0) allRanges(tree,linear);
    }
    // Consecutive updates to one leaf and first/last leaves must rebuild ancestors.
    for (std::size_t index : {std::size_t{0},data.size()-1,std::size_t{0}}) {
        tree.update(index,42); linear.update(index,42); allRanges(tree,linear);
    }
    std::cout << "SegmentTree: " << checks << " checks passed (10,000 update/query iterations).\n";
}
