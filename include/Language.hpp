#pragma once
#include <string>
#include <string_view>

namespace risktree {
enum class Language { Korean, English };
Language language();
void setLanguage(Language value);
// References remain valid when the language changes, including labels bound to FTXUI controls.
std::string& tr(std::string_view key);
std::string localizedStatus(std::string_view message);
}
