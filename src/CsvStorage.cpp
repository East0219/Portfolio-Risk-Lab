#include "CsvStorage.hpp"
#include <charconv>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <string_view>

namespace risktree {
namespace {
std::string displayPath(const std::filesystem::path& path) {
    const auto bytes=path.u8string();
    return {bytes.begin(),bytes.end()};
}
[[noreturn]] void fail(const std::string& source, std::size_t line, const std::string& reason) {
    throw CsvError(source + ":" + std::to_string(line) + ": " + reason);
}
std::vector<std::string> fields(const std::string& line) {
    std::vector<std::string> result;
    std::size_t i = 0;
    for (;;) {
        std::string field;
        if (i < line.size() && line[i] == '"') {
            ++i;
            bool closed = false;
            while (i < line.size()) {
                if (line[i] == '"') {
                    ++i;
                    if (i < line.size() && line[i] == '"') { field += '"'; ++i; }
                    else { closed = true; break; }
                } else field += line[i++];
            }
            if (!closed) throw std::invalid_argument("Unclosed quote; multiline fields are unsupported");
            if (i < line.size() && line[i] != ',') throw std::invalid_argument("Characters after closing quote");
        } else {
            while (i < line.size() && line[i] != ',') {
                if (line[i] == '"') throw std::invalid_argument("Unexpected quote in unquoted field");
                field += line[i++];
            }
        }
        if (field.find_first_of("\r\n") != std::string::npos || field.find('\0') != std::string::npos)
            throw std::invalid_argument("Control character in field");
        result.push_back(std::move(field));
        if (i == line.size()) break;
        ++i;
    }
    return result;
}
double number(const std::string& text) {
    double value = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || !std::isfinite(value))
        throw std::invalid_argument("Invalid finite number: " + text);
    return value;
}
template<class Consume>
std::size_t readRows(std::istream& input, const std::string& source,
              const std::vector<std::string>& header, Consume consume, bool portfolio = false) {
    std::string line;
    std::size_t lineNumber = 0;
    auto extended = header;
    if (portfolio) extended.push_back("asset_class");
    auto synthetic = extended;
    if (portfolio) synthetic.push_back("data_source");
    std::size_t columns = 0;
    bool sawHeader = false;
    while (std::getline(input, line)) {
        ++lineNumber;
        if (lineNumber == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        try {
            auto row = fields(line);
            if (!sawHeader) {
                columns = row.size();
                if (row != header && row != extended && row != synthetic)
                    throw std::invalid_argument("Unexpected CSV header or column order");
                sawHeader = true;
            } else {
                if (row.size() != columns) throw std::invalid_argument("Wrong column count");
                consume(row);
            }
        } catch (const std::invalid_argument& error) { fail(source, lineNumber, error.what()); }
    }
    if (input.bad() || (input.fail() && !input.eof())) fail(source, lineNumber + 1, "Read failed");
    if (!sawHeader) fail(source, lineNumber + 1, "Missing CSV header");
    return columns;
}
std::string quoted(const std::string& value) {
    if (value.find_first_of("\r\n") != std::string::npos || value.find('\0') != std::string::npos)
        throw CsvError("Cannot serialize multiline or NUL-containing field");
    std::string output = "\"";
    for (char c : value) { output += c; if (c == '"') output += '"'; }
    return output + '"';
}
void emit(std::ostream& output, const std::string& contents) {
    output << contents;
    if (!output) throw CsvError("CSV write failed");
}
std::ostringstream buffer() {
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << std::setprecision(std::numeric_limits<double>::max_digits10);
    return output;
}
template<class Write>
void save(const std::filesystem::path& path, Write write) {
    // Validate and serialize before opening the destination for truncation.
    auto contents = buffer();
    write(contents);
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) throw CsvError(displayPath(path) + ": cannot open for writing");
    emit(output, contents.str());
    output.close();
    if (!output) throw CsvError(displayPath(path) + ": close/write failed");
}
} // namespace
std::vector<std::string> CsvStorage::parseRow(const std::string& line) { return fields(line); }
Portfolio CsvStorage::readPortfolio(std::istream& input, const std::string& source, bool* synthetic) {
    Portfolio result;
    const auto columns=readRows(input, source, {"ticker", "quantity", "average_cost"}, [&](const auto& row) {
        if(row.size()==5 && row[4]!="synthetic") throw std::invalid_argument("Invalid CSV data source");
        result.add({row[0], number(row[1]), number(row[2]), row.size() >= 4 ? row[3] : ""});
    }, true);
    if(synthetic) *synthetic=columns==5;
    return result;
}
std::vector<PriceSeries> CsvStorage::readPrices(std::istream& input, const std::string& source) {
    std::vector<PriceSeries> result;
    readRows(input, source, {"date", "ticker", "close"}, [&](const auto& row) {
        std::size_t index = 0;
        while (index < result.size() && result[index].ticker() != row[1]) ++index;
        if (index == result.size()) result.emplace_back(row[1]);
        result[index].append({row[0], number(row[2])});
    });
    return result;
}
void CsvStorage::writePortfolio(std::ostream& output, const Portfolio& portfolio, bool synthetic) {
    auto contents = buffer();
    contents << "ticker,quantity,average_cost,asset_class" << (synthetic ? ",data_source\n" : "\n");
    for (const auto& position : portfolio.positions())
        contents << quoted(position.ticker) << ',' << position.quantity << ',' << position.averageCost
                 << ',' << quoted(position.assetClass) << (synthetic ? ",synthetic\n" : "\n");
    emit(output, contents.str());
}
void CsvStorage::writePrices(std::ostream& output, const std::vector<PriceSeries>& series) {
    auto contents = buffer();
    contents << "date,ticker,close\n";
    for (std::size_t i = 0; i < series.size(); ++i) {
        if (series[i].empty()) throw CsvError("Cannot serialize an empty ticker series");
        for (std::size_t j = 0; j < i; ++j)
            if (series[j].ticker() == series[i].ticker()) throw CsvError("Duplicate series ticker");
        for (const auto& point : series[i].points())
            contents << point.date << ',' << quoted(series[i].ticker()) << ',' << point.close << '\n';
    }
    emit(output, contents.str());
}
Portfolio CsvStorage::loadPortfolio(const std::filesystem::path& path, bool* synthetic) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw CsvError(displayPath(path) + ": cannot open for reading");
    return readPortfolio(input, displayPath(path), synthetic);
}
std::vector<PriceSeries> CsvStorage::loadPrices(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw CsvError(displayPath(path) + ": cannot open for reading");
    return readPrices(input, displayPath(path));
}
void CsvStorage::savePortfolio(const std::filesystem::path& path, const Portfolio& portfolio, bool synthetic) {
    save(path, [&](auto& output) { writePortfolio(output, portfolio, synthetic); });
}
void CsvStorage::savePrices(const std::filesystem::path& path, const std::vector<PriceSeries>& series) {
    save(path, [&](auto& output) { writePrices(output, series); });
}
} // namespace risktree
