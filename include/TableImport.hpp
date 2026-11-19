#pragma once
#include "Portfolio.hpp"
#include <array>
#include <filesystem>
namespace risktree {
using TableRow = std::vector<std::string>;
struct ImportTable { std::string name; std::vector<TableRow> rows; };
enum class ImportField { Ticker, Quantity, Cost, Price, Category, Date, Count };
constexpr auto fieldCount = static_cast<std::size_t>(ImportField::Count);
using ColumnMap = std::array<int, fieldCount>; // -1 for an unassigned column
enum class ImportKind { Holdings, History };
struct ImportedData { Portfolio portfolio; std::vector<PriceSeries> history; };
std::vector<ImportTable> openTables(const std::filesystem::path& path);
std::vector<ImportTable> openWorkbook(const std::filesystem::path& path);
ColumnMap matchHeaders(const TableRow& header);
ImportedData previewTable(const ImportTable&, std::size_t header, const ColumnMap&, ImportKind,
    const std::string& snapshot, const Portfolio&, const std::vector<PriceSeries>&,
    const std::vector<std::string>& priceOverrides = {});
}
