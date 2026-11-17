#include "BenchmarkRunner.hpp"
#include "LinearRiskCalculator.hpp"
#include "SegmentTree.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <locale>
#include <memory>
#include <random>
#include <sstream>
#include <stdexcept>
#include <thread>

#ifndef RISKTREE_BUILD_FLAGS
#define RISKTREE_BUILD_FLAGS "not recorded"
#endif
namespace risktree {
namespace {
using Clock=std::chrono::steady_clock;
struct Query { std::size_t begin,end; };
struct Update { std::size_t index; double value; };
volatile double consumed=0;
// All result fields participate in a checksum, consumed outside timed regions.
double checksum(const RiskResult& r) {
    return r.maxPrice+r.minPrice+r.maxDrawdown+1e-6*static_cast<double>(
        r.maxIndex+r.minIndex+r.drawdownPeakIndex+r.drawdownTroughIndex);
}
bool equal(const RiskResult& a,const RiskResult& b) {
    return a.maxPrice==b.maxPrice && a.minPrice==b.minPrice && a.maxDrawdown==b.maxDrawdown &&
        a.maxIndex==b.maxIndex && a.minIndex==b.minIndex &&
        a.drawdownPeakIndex==b.drawdownPeakIndex && a.drawdownTroughIndex==b.drawdownTroughIndex;
}
void verify(const LinearRiskCalculator& linear,const SegmentTree& tree,const std::vector<Query>& queries) {
    for (const auto& q:queries)
        if (!equal(*linear.query(q.begin,q.end),*tree.query(q.begin,q.end)))
            throw std::runtime_error("Benchmark correctness mismatch");
}
double elapsed(Clock::time_point start) {
    return std::chrono::duration<double,std::nano>(Clock::now()-start).count();
}
double median(std::vector<double> values) {
    // Direct insertion sort for the small repetition vector.
    for (std::size_t i=1;i<values.size();++i) {
        double v=values[i];auto j=i;
        while (j && v<values[j-1]) { values[j]=values[j-1];--j; } values[j]=v;
    }
    const auto mid=values.size()/2;
    return values.size()%2 ? values[mid] : (values[mid-1]+values[mid])/2;
}
template<class Calculator>
double measure(const std::string& operation,const std::vector<double>& data,
               const std::vector<Query>& queries,const std::vector<Update>& updates) {
    std::unique_ptr<Calculator> calculator;
    if (operation!="build" && operation!="total") calculator=std::make_unique<Calculator>(data);
    double sum=0;
    const auto start=Clock::now();
    if (operation=="build" || operation=="total") calculator=std::make_unique<Calculator>(data);
    if (operation=="update" || operation=="total")
        for (const auto& u:updates) calculator->update(u.index,u.value);
    if (operation=="query" || operation=="total")
        for (const auto& q:queries) sum+=checksum(*calculator->query(q.begin,q.end));
    const double ns=elapsed(start);
    // Reading every changed value prevents removal of update loops without
    // charging result consumption or object destruction to their timing.
    if (operation=="update" || operation=="total")
        for (const auto& u:updates) sum+=calculator->at(u.index);
    sum+=calculator->at(0)+calculator->at(calculator->size()-1);
    consumed=sum;
    return ns;
}
std::string quote(const std::string& value) {
    std::string result="\"";for (char c:value) { result+=c;if(c=='"') result+='"'; }
    return result+'"';
}
}
BenchmarkReport BenchmarkRunner::run(const BenchmarkConfig& config,std::ostream* progress) {
    if (config.sizes.empty() || !config.repetitions || !config.queries || !config.updates)
        throw std::invalid_argument("Benchmark sizes/counts must be nonempty and positive");
    for (auto n:config.sizes) if (!n) throw std::invalid_argument("Benchmark size must be positive");
    BenchmarkReport report;report.config=config;report.buildFlags=RISKTREE_BUILD_FLAGS;
#ifdef _WIN32
    report.os="Windows";
#else
    report.os="Linux/Unix";
#endif
#ifdef _MSC_VER
    report.compiler="MSVC "+std::to_string(_MSC_VER);
#elif defined(__clang__)
    report.compiler="Clang " __clang_version__;
#elif defined(__GNUC__)
    report.compiler="GCC " __VERSION__;
#else
    report.compiler="unknown";
#endif
    report.hardwareThreads=std::thread::hardware_concurrency();
#ifdef _MSC_VER
    char* processor=nullptr;std::size_t processorLength=0;
    if (_dupenv_s(&processor,&processorLength,"PROCESSOR_IDENTIFIER") == 0 && processor)
        report.cpu=processor;
    else report.cpu="unknown";
    std::free(processor);
#else
    const char* processor=std::getenv("PROCESSOR_IDENTIFIER");
    report.cpu=processor ? processor : "unknown";
#endif
#ifndef _WIN32
    std::ifstream cpuInfo("/proc/cpuinfo");std::string cpuLine;
    while (std::getline(cpuInfo,cpuLine)) if(cpuLine.rfind("model name",0)==0) {
        const auto pos=cpuLine.find(':');if(pos!=std::string::npos) report.cpu=cpuLine.substr(pos+1);break;
    }
#endif
    for (auto n:config.sizes) {
        if(progress) *progress << "Benchmark N=" << n << " ..." << std::endl;
        std::mt19937 rng(config.seed);
        std::vector<double> data(n);
        for(auto& v:data) v=10+static_cast<double>(rng()%100000)/100;
        std::vector<Update> updates;
        for(std::size_t i=0;i<config.updates;++i) updates.push_back({rng()%n,10+static_cast<double>(rng()%100000)/100});
        std::vector<std::vector<Query>> workloads(3);
        for(std::size_t i=0;i<config.queries;++i) {
            const std::size_t begin=rng()%n;
            const auto length=std::min(std::size_t{32},n-begin);
            workloads[0].push_back({begin,begin+1+rng()%length});
            std::size_t a=rng()%n,b=rng()%n;if(a>b) std::swap(a,b);
            workloads[1].push_back({a,b+1});workloads[2].push_back({0,n});
        }
        LinearRiskCalculator linear(data);SegmentTree tree(data);
        for(const auto& queries:workloads) verify(linear,tree,queries);
        for(const auto& u:updates) { linear.update(u.index,u.value);tree.update(u.index,u.value); }
        for(const auto& u:updates) if(linear.at(u.index)!=tree.at(u.index)) throw std::runtime_error("Update mismatch");
        for(const auto& queries:workloads) verify(linear,tree,queries);
        const auto firstRow=report.measurements.size();
        const auto collect=[&](const std::string& operation,const std::string& name,const std::vector<Query>& queries) {
            BenchmarkMeasurement row{n,operation=="build" ? 1 : operation=="update" ? config.updates : config.queries,
                linear.storageBytes(),tree.storageBytes(),operation,name,{},{},0,0,std::nullopt,std::nullopt};
            // One unrecorded warmup for each method and workload.
            (void)measure<LinearRiskCalculator>(operation,data,queries,updates);
            (void)measure<SegmentTree>(operation,data,queries,updates);
            for(std::size_t repeat=0;repeat<config.repetitions;++repeat) {
                double a,b;
                if(repeat%2==0) {
                    a=measure<LinearRiskCalculator>(operation,data,queries,updates);
                    b=measure<SegmentTree>(operation,data,queries,updates);
                } else {
                    b=measure<SegmentTree>(operation,data,queries,updates);
                    a=measure<LinearRiskCalculator>(operation,data,queries,updates);
                }
                row.linearSamplesNs.push_back(a);row.treeSamplesNs.push_back(b);
            }
            row.linearMedianNs=median(row.linearSamplesNs);row.treeMedianNs=median(row.treeSamplesNs);
            if(row.treeMedianNs>0) row.speedup=row.linearMedianNs/row.treeMedianNs;
            report.measurements.push_back(std::move(row));
        };
        collect("build","none",{});collect("update","none",{});
        for(std::size_t i=0;i<workloads.size();++i) {
            const std::string name=i==0 ? "short" : i==1 ? "random" : "full";
            collect("query",name,workloads[i]);collect("total",name,workloads[i]);
        }
        const auto& build=report.measurements[firstRow];
        for(std::size_t i=firstRow;i<report.measurements.size();++i) {
            auto& row=report.measurements[i];
            if(row.operation!="query") continue;
            const double saving=(row.linearMedianNs-row.treeMedianNs)/static_cast<double>(config.queries);
            if(saving>0) row.breakEvenQueries=std::ceil(std::max(0.0,build.treeMedianNs-build.linearMedianNs)/saving);
        }
    }
    return report;
}
void BenchmarkRunner::writeCsv(std::ostream& output,const BenchmarkReport& report) {
    // Isolated classic-locale formatting; do not alter the caller's stream state.
    std::ostringstream csv;csv.imbue(std::locale::classic());csv<<std::setprecision(17);
    csv<<"os,cpu,compiler,build_flags,hardware_threads,seed,repetitions,query_count,update_count,n,operation,workload,sample,operations,linear_ns,tree_ns,speedup,break_even_queries,linear_storage_bytes,tree_storage_bytes\n";
    for(const auto& row:report.measurements) {
        const auto emit=[&](const std::string& sample,double a,double b,bool summary) {
            csv<<quote(report.os)<<','<<quote(report.cpu)<<','<<quote(report.compiler)<<','<<quote(report.buildFlags)<<','
                <<report.hardwareThreads<<','<<report.config.seed<<','<<report.config.repetitions<<','
                <<report.config.queries<<','<<report.config.updates<<','<<row.size<<','<<row.operation<<','<<row.workload<<','
                <<sample<<','<<row.operations<<','<<a<<','<<b<<',';
            if(summary && row.speedup) csv<<*row.speedup;
            csv<<',';if(summary && row.breakEvenQueries) csv<<*row.breakEvenQueries;
            csv<<','<<row.linearStorageBytes<<','<<row.treeStorageBytes<<'\n';
        };
        if(row.linearSamplesNs.size()!=row.treeSamplesNs.size()) throw std::invalid_argument("Invalid sample pairs");
        for(std::size_t i=0;i<row.linearSamplesNs.size();++i)
            emit(std::to_string(i),row.linearSamplesNs[i],row.treeSamplesNs[i],false);
        emit("median",row.linearMedianNs,row.treeMedianNs,true);
    }
    output<<csv.str();if(!output) throw std::runtime_error("Benchmark CSV write failed");
}
void BenchmarkRunner::saveCsv(const std::filesystem::path& path,const BenchmarkReport& report) {
    std::ofstream output(path,std::ios::binary);
    if(!output) throw std::runtime_error("Cannot open benchmark CSV: "+path.string());
    writeCsv(output,report);output.close();
    if(!output) throw std::runtime_error("Cannot finish benchmark CSV: "+path.string());
}
} // namespace risktree
