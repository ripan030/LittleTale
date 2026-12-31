#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace littletales {

struct ChildProfile {
    int64_t id = 0;
    std::string name;
    int age = 0;
    std::string language = "English";
    std::vector<std::string> favourites;  // Such as "food: mango"; optional
    std::string pronoun;                  // "she", "he" or empty if not given
};

enum class ProfileError {
    None,
    InvalidName,
    InvalidAge,
    UnsupportedLanguage,
    InvalidFavourite,
    InvalidPronoun,
    InvalidFile
};

} // namespace littletales
