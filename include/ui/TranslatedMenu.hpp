#pragma once
#include "Language.hpp"
#include "ftxui.hpp"

namespace risktree::ui {
// Menu labels are resolved on each render; selection uses the original index.
class TranslatedMenu final : public ftxui::ConstStringListRef::Adapter {
public:
    explicit TranslatedMenu(std::vector<std::string> keys):keys_(std::move(keys)) {}
    std::size_t size() const override {return keys_.size();}
    std::string_view operator[](std::size_t i) const override {return tr(keys_.at(i));}
private:
    std::vector<std::string> keys_;
};
inline ftxui::ConstStringListRef menuLabels(std::initializer_list<std::string> keys) {
    return std::make_unique<TranslatedMenu>(keys);
}
}
