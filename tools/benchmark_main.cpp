#include "BenchmarkRunner.hpp"

#include <exception>
#include <iostream>
#include <stdexcept>
#include <string_view>

// Report experiment only; no AppController, financial UI, or FTXUI dependency.
int main(int argc,char* argv[]) {
    if(argc==2 && std::string_view(argv[1])=="--help") {
        std::cout<<"RiskTree report benchmark\nUsage: risktree_benchmark [output.csv]\n"
            <<"Default output: results/benchmark.csv\n";return 0;
    }
    if(argc>2 || (argc==2 && std::string_view(argv[1]).starts_with("--"))) {
        std::cerr<<"Invalid arguments. Use --help.\n";return 1;
    }
    try {
        const std::filesystem::path path=argc==2 ? argv[1] : "results/benchmark.csv";
        if(path.empty()) throw std::invalid_argument("Empty benchmark output path");
        if(path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
        const auto report=risktree::BenchmarkRunner::run({},&std::cout);
        risktree::BenchmarkRunner::saveCsv(path,report);
        for(const auto& row:report.measurements) {
            std::cout<<row.size<<' '<<row.operation<<'/'<<row.workload
                <<" linear_ns="<<row.linearMedianNs<<" tree_ns="<<row.treeMedianNs;
            if(row.speedup) std::cout<<" speedup="<<*row.speedup;
            if(row.operation=="query") {
                std::cout<<" break_even_queries=";
                if(row.breakEvenQueries) std::cout<<*row.breakEvenQueries;else std::cout<<"none";
            }
            std::cout<<'\n';
        }
        std::cout<<"Measured results saved to "<<path.string()<<'\n';return 0;
    } catch(const std::exception& error) {
        std::cerr<<"Benchmark failed: "<<error.what()<<'\n';return 1;
    }
}
