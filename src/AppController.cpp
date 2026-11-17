#include "AppController.hpp"
#include "BenchmarkRunner.hpp"

#include <iostream>
#include <stdexcept>
#include <string_view>

namespace risktree {

int AppController::run(int argc, char* argv[]) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "RiskTree - What-if Portfolio Risk Analyzer\n"
                     "Usage: risktree [--help|--demo|--benchmark [output.csv]]\n"
                     "Benchmark default output: results/benchmark.csv\n"
                     "Dashboard and demo integration are not implemented yet.\n";
        return 0;
    }
    if ((argc == 2 || argc == 3) && std::string_view(argv[1]) == "--benchmark") {
        try {
            const std::filesystem::path output=argc == 3 ? argv[2] : "results/benchmark.csv";
            if (output.empty()) throw std::invalid_argument("Empty benchmark output path");
            if (output.has_parent_path()) std::filesystem::create_directories(output.parent_path());
            const auto report=BenchmarkRunner::run({},&std::cout);
            BenchmarkRunner::saveCsv(output,report);
            for (const auto& row:report.measurements) {
                std::cout << row.size << ' ' << row.operation << '/' << row.workload
                    << " linear_ns=" << row.linearMedianNs << " tree_ns=" << row.treeMedianNs;
                if (row.speedup) std::cout << " speedup=" << *row.speedup;
                if (row.operation == "query") {
                    std::cout << " break_even_queries=";
                    if (row.breakEvenQueries) std::cout << *row.breakEvenQueries;
                    else std::cout << "none";
                }
                std::cout << '\n';
            }
            std::cout << "Measured results saved to " << output.string() << '\n';
            return 0;
        } catch (const std::exception& error) {
            std::cerr << "Benchmark failed: " << error.what() << '\n';
            return 1;
        }
    }
    if (argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--demo")) {
        std::cerr << "Requested mode is not implemented in this scaffold.\n";
        return 2;
    }
    std::cerr << "Invalid arguments. Use --help.\n";
    return 1;
}

} // namespace risktree
