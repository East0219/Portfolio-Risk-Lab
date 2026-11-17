#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

namespace risktree {

struct BenchmarkConfig {
    std::vector<std::size_t> sizes{1000,10000,100000,1000000};
    std::size_t repetitions=5, queries=128, updates=4096;
    std::uint32_t seed=42;
};
struct BenchmarkMeasurement {
    std::size_t size, operations, linearStorageBytes, treeStorageBytes;
    std::string operation, workload;
    std::vector<double> linearSamplesNs, treeSamplesNs;
    double linearMedianNs=0, treeMedianNs=0;
    std::optional<double> speedup, breakEvenQueries;
};
struct BenchmarkReport {
    BenchmarkConfig config;
    std::string os, cpu, compiler, buildFlags;
    unsigned hardwareThreads=0;
    std::vector<BenchmarkMeasurement> measurements;
};
class BenchmarkRunner {
public:
    static BenchmarkReport run(const BenchmarkConfig& config = {}, std::ostream* progress = nullptr);
    static void writeCsv(std::ostream&, const BenchmarkReport&);
    static void saveCsv(const std::filesystem::path&, const BenchmarkReport&);
};

} // namespace risktree
