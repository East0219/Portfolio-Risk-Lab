#pragma once
#include <filesystem>
#include <map>
#include <string>
#include <cstdint>
namespace risktree::xlsx {
class WorkbookArchive {
public:
    explicit WorkbookArchive(const std::filesystem::path&);
    std::string read(const std::string& member) const;
private:
    struct Entry { std::size_t offset, compressed, size; unsigned method; std::uint32_t crc; };
    std::string bytes_;
    std::map<std::string,Entry> entries_;
};
}
