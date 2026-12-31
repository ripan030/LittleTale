#pragma once

#include <cstdint>
#include <string>

namespace littletales {

// A story theme made by a parent
struct CustomTheme {
    std::int64_t id = 0;  // 0 until saved
    std::string name;
    std::string setting;  // What the place is like
    std::string mood;     // "gentle", "funny" or "exciting"
    std::string picture;  // One of kThemePictures
    bool deleted = false;  // Kept only because a saved story still uses it
};

inline constexpr const char* kThemePictures[] = {"leaf", "boat", "balloon",
                                                 "song", "gift", "star"};

// The ID a story saves for a parent's theme
inline constexpr const char* kCustomThemePrefix = "custom-";
inline std::string customThemeId(std::int64_t id) {
    return kCustomThemePrefix + std::to_string(id);
}

}  // namespace littletales
