#include "theme/theme_catalog.h"

#include <algorithm>
#include <cctype>

#include "common/text.h"

namespace littletales {

namespace {

// UTF-8 characters: every byte but the continuation bytes starts one
std::size_t length(const std::string& text) {
    return std::count_if(text.begin(), text.end(),
                         [](unsigned char c) { return (c & 0xC0) != 0x80; });
}

// New lines could add instructions to a prompt, and braces its placeholders
bool safe(const std::string& text) {
    return std::none_of(text.begin(), text.end(), [](unsigned char c) {
        return std::iscntrl(c) || c == '{' || c == '}';
    });
}

std::string tone(const std::string& mood) {
    if (mood == "funny") return "Playful, funny, and light";
    if (mood == "exciting") return "Lively and exciting, but never scary";
    return "Gentle, happy, and calm";
}

}  // namespace

Result<CustomTheme, ThemeError> validateTheme(const CustomTheme& raw) {
    const auto invalid = [](const char* why) {
        return Result<CustomTheme, ThemeError>::failure(ThemeError::Invalid, why);
    };

    CustomTheme theme = raw;
    theme.name = trim(raw.name);
    theme.setting = trim(raw.setting);
    if (theme.name.empty()) return invalid("Give the theme a name.");
    if (length(theme.name) > kMaxThemeName) return invalid("The name is too long.");
    if (theme.setting.empty()) return invalid("Say what it is like.");
    if (length(theme.setting) > kMaxThemeSetting) return invalid("The description is too long.");
    if (!safe(theme.name) || !safe(theme.setting)) {
        return invalid("Use one line, without { or }.");
    }
    if (theme.mood != "gentle" && theme.mood != "funny" && theme.mood != "exciting") {
        return invalid("Pick a mood.");
    }
    if (std::find(std::begin(kThemePictures), std::end(kThemePictures), theme.picture) ==
        std::end(kThemePictures)) {
        return invalid("Pick a picture.");
    }
    return Result<CustomTheme, ThemeError>::success(theme);
}

std::optional<ThemeContext> findTheme(const StoryConfig& config,
                                      const std::vector<CustomTheme>& own,
                                      const std::string& theme_id,
                                      bool include_deleted) {
    if (const auto built_in = config.getThemeById(theme_id)) return built_in;

    for (const auto& theme : own) {
        if (customThemeId(theme.id) == theme_id && (include_deleted || !theme.deleted)) {
            return ThemeContext{theme_id, theme.name, theme.setting, tone(theme.mood)};
        }
    }
    return std::nullopt;
}

std::optional<ThemeContext> findTheme(const StoryConfig& config,
                                      const IStoryRepository& repository,
                                      const std::string& theme_id,
                                      bool include_deleted) {
    const auto own = repository.listThemes();
    return findTheme(config, own.ok ? own.value : std::vector<CustomTheme>{}, theme_id,
                     include_deleted);
}

}  // namespace littletales
