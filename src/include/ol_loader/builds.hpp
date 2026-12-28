#pragma once
// Stands in for the header of the same name in XS-GTA6-PS5, which lists the game versions that menu supports.
// process.cpp only needs this one function from it.
#include <optional>
#include <string>
#include <string_view>

namespace ol::loader {
std::optional<std::string> jsonString(std::string_view text, std::string_view key);
}
