#include "profile/profile_loader.h"
#include "profile/profile_validator.h"

#include <fstream>
#include <nlohmann/json.hpp>

namespace littletales {

Result<ChildProfile, ProfileError> loadProfile(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        return Result<ChildProfile, ProfileError>::failure(
            ProfileError::InvalidFile, "Could not open profile: " + path);
    }

    ChildProfile profile;
    try {
        const auto doc = nlohmann::json::parse(file);
        profile.name = doc.at("name").get<std::string>();
        profile.age = doc.at("age").get<int>();
        profile.language = doc.value("language", profile.language);
        profile.favourites = doc.value("favourites", profile.favourites);
        profile.pronoun = doc.value("pronoun", profile.pronoun);
    } catch (const nlohmann::json::exception& e) {
        return Result<ChildProfile, ProfileError>::failure(
            ProfileError::InvalidFile, "Bad profile " + path + ": " + e.what());
    }
    return validateProfile(profile);
}

} // namespace littletales
