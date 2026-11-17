#include "BenchmarkRunner.hpp"
#include "LinearRiskCalculator.hpp"
#include "SegmentTree.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>
namespace {
int checks=0;
void check(bool ok) { ++checks;if(!ok) throw std::runtime_error("Benchmark assertion failed"); }
template<class E,class F> void rejects(F f) { ++checks;try{f();}catch(const E&){return;}throw std::runtime_error("Expected benchmark error"); }
}
void runBenchmarkTests() {
    using namespace risktree;
    BenchmarkConfig config;config.sizes={32,65};config.repetitions=3;config.queries=8;config.updates=16;
    const auto report=BenchmarkRunner::run(config);
    check(report.measurements.size()==16 && !report.compiler.empty() && !report.os.empty());
    for(const auto& row:report.measurements) {
        check(row.linearSamplesNs.size()==3 && row.treeSamplesNs.size()==3);
        for(double ns:row.linearSamplesNs) check(std::isfinite(ns) && ns>=0);
        for(double ns:row.treeSamplesNs) check(std::isfinite(ns) && ns>=0);
        auto a=row.linearSamplesNs;
        // Independent median for three samples without using the runner code.
        const double am=a[0]+a[1]+a[2]-std::min(a[0],std::min(a[1],a[2]))-std::max(a[0],std::max(a[1],a[2]));
        check(std::abs(am-row.linearMedianNs)<1e-6);
        check(row.linearStorageBytes>=row.size*sizeof(double) && row.treeStorageBytes>row.linearStorageBytes);
        if(row.speedup) check(std::isfinite(*row.speedup) && *row.speedup>=0);
        if(row.operation=="query") {
            check(row.operations==8);
            if(row.linearMedianNs<=row.treeMedianNs) check(!row.breakEvenQueries);
            else {
                check(row.breakEvenQueries.has_value());
                const auto buildIndex=row.size==32 ? 0 : 8;
                const auto& build=report.measurements[buildIndex];
                const double expected=std::ceil(std::max(0.0,build.treeMedianNs-build.linearMedianNs)/
                    ((row.linearMedianNs-row.treeMedianNs)/8));
                check(*row.breakEvenQueries==expected);
            }
        }
    }
    std::ostringstream csv;BenchmarkRunner::writeCsv(csv,report);
    check(csv.str().find("build_flags")!=std::string::npos && csv.str().find("median")!=std::string::npos);
    std::size_t lines=0;for(char c:csv.str()) if(c=='\n') ++lines;
    check(lines==65); // 16 measurements x (3 samples + median), plus header.
    rejects<std::runtime_error>([&]{ std::ostringstream bad;bad.setstate(std::ios::badbit);BenchmarkRunner::writeCsv(bad,report); });
    rejects<std::runtime_error>([&]{ BenchmarkRunner::saveCsv("build/no_benchmark_directory/out.csv",report); });
    for(unsigned i=0;i<5;++i) {
        auto bad=config;
        if(i==0) bad.sizes.clear();if(i==1) bad.sizes={0};if(i==2) bad.repetitions=0;
        if(i==3) bad.queries=0;if(i==4) bad.updates=0;
        rejects<std::invalid_argument>([&]{(void)BenchmarkRunner::run(bad);});
    }
    check(LinearRiskCalculator{}.storageBytes()==0 && SegmentTree{}.storageBytes()==0);
    std::cout << "BenchmarkRunner: " << checks << " checks passed.\n";
}
