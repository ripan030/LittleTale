#include "profile/profile_validator.h"
#include "common/text.h"
#include <algorithm>
#include <cctype>
#include <utility>

namespace littletales {

namespace {

// Newlines and other control characters could add instructions to a prompt
bool hasControlChars(const std::string& str) {
    return std::any_of(str.begin(), str.end(), [](unsigned char ch) {
        return std::iscntrl(ch);
    });
}

}  // namespace

Result<ChildProfile, ProfileError> validateProfile(
    const ChildProfile& raw_profile,
    const ProfileRules& rules) {
    ChildProfile normalized = raw_profile;
    normalized.name = trim(raw_profile.name);
    normalized.language = trim(raw_profile.language);

    if (normalized.name.empty() || normalized.name.size() > rules.max_name_length) {
        return Result<ChildProfile, ProfileError>::failure(
            ProfileError::InvalidName,
            "Child name must be between 1 and " + std::to_string(rules.max_name_length) + " characters.");
    }

    if (hasControlChars(normalized.name)) {
        return Result<ChildProfile, ProfileError>::failure(
            ProfileError::InvalidName,
            "Child name cannot contain control characters.");
    }

    if (normalized.age < rules.min_age || normalized.age > rules.max_age) {
        return Result<ChildProfile, ProfileError>::failure(
            ProfileError::InvalidAge,
            "Child age must be between " + std::to_string(rules.min_age) +
                " and " + std::to_string(rules.max_age) + ".");
    }

    // Case-insensitive language matching against configured allowlist
    auto lang_it = std::find_if(
        rules.supported_languages.begin(),
        rules.supported_languages.end(),
        [&](const std::string& allowed) {
            if (allowed.size() != normalized.language.size()) return false;
            return std::equal(
                allowed.begin(), allowed.end(), normalized.language.begin(),
                [](unsigned char a, unsigned char b) {
                    return std::tolower(a) == std::tolower(b);
                });
        });

    if (lang_it == rules.supported_languages.end()) {
        return Result<ChildProfile, ProfileError>::failure(
            ProfileError::UnsupportedLanguage,
            "Unsupported language: " + normalized.language);
    }

    // Canonicalize casing (e.g., "english" -> "English")
    normalized.language = *lang_it;

    bool favourites_ok = normalized.favourites.size() <= rules.max_favourites;
    for (auto& favourite : normalized.favourites) {
        favourite = trim(favourite);
        favourites_ok = favourites_ok && !favourite.empty() &&
                        favourite.size() <= rules.max_favourite_length &&
                        !hasControlChars(favourite);
    }
    if (!favourites_ok) {
        return Result<ChildProfile, ProfileError>::failure(
            ProfileError::InvalidFavourite,
            "Give at most " + std::to_string(rules.max_favourites) +
                " favourites, each a short single line.");
    }

    normalized.pronoun = trim(normalized.pronoun);
    std::transform(normalized.pronoun.begin(), normalized.pronoun.end(), normalized.pronoun.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    if (!normalized.pronoun.empty() && normalized.pronoun != "she" && normalized.pronoun != "he") {
        return Result<ChildProfile, ProfileError>::failure(
            ProfileError::InvalidPronoun, "Choose \"she\", \"he\" or neither.");
    }

    return Result<ChildProfile, ProfileError>::success(normalized);
}

} // namespace littletales
