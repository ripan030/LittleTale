#pragma once

#include "common/result.h"
#include "profile/profile_types.h"
#include <cstddef>
#include <string>
#include <vector>

namespace littletales {

struct ProfileRules {
    int min_age = 2;
    int max_age = 12;
    std::size_t max_name_length = 40;
    std::size_t max_favourites = 10;
    std::size_t max_favourite_length = 60;
    std::vector<std::string> supported_languages = {"English", "Hindi"};
};

// Returns the profile trimmed and with canonical language casing, or why it was
// rejected. Call before IStoryRepository::saveChildProfile.
Result<ChildProfile, ProfileError> validateProfile(
    const ChildProfile& profile,
    const ProfileRules& rules = {});

} // namespace littletales
