#pragma once

#include <algorithm>
#include <cctype>
#include <string>

namespace littletales {

// Without the white space at both ends
inline std::string trim(const std::string& text) {
    const auto space = [](unsigned char c) { return std::isspace(c) != 0; };
    const auto first = std::find_if_not(text.begin(), text.end(), space);
    if (first == text.end()) return "";
    return std::string(first, std::find_if_not(text.rbegin(), text.rend(), space).base());
}

}  // namespace littletales
