#pragma once
#include "Portfolio.hpp"
#include <filesystem>
#include <iosfwd>
#include <stdexcept>
#include <string>
#include <vector>

namespace risktree {
class CsvError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};
// Strict documented schemas; loaders return new objects, preserving caller state.
class CsvStorage {
public:
    static std::vector<std::string> parseRow(const std::string& line);
    static Portfolio readPortfolio(std::istream&, const std::string& source = "<stream>", bool* synthetic = nullptr);
    static std::vector<PriceSeries> readPrices(std::istream&, const std::string& source = "<stream>");
    static void writePortfolio(std::ostream&, const Portfolio&, bool synthetic = false);
    static void writePrices(std::ostream&, const std::vector<PriceSeries>&);
    static Portfolio loadPortfolio(const std::filesystem::path&, bool* synthetic = nullptr);
    static std::vector<PriceSeries> loadPrices(const std::filesystem::path&);
    static void savePortfolio(const std::filesystem::path&, const Portfolio&, bool synthetic = false);
    static void savePrices(const std::filesystem::path&, const std::vector<PriceSeries>&);
};
} // namespace risktree
