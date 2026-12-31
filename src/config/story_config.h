#pragma once

#include "common/result.h"
#include "config/story_recipe.h"
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace littletales {

// The themes and story recipe read from the config folder.
class StoryConfig {
public:
    explicit StoryConfig(std::filesystem::path config_dir);
    ~StoryConfig() = default;

    // Loads and validates both themes.json and story_recipe.json
    Result<bool, ConfigError> load();

    // Theme queries
    std::vector<ThemeContext> getAllThemes() const;
    std::optional<ThemeContext> getThemeById(const std::string& theme_id) const;

    // Recipe access
    const StoryRecipe& getStoryRecipe() const noexcept { return recipe_; }

private:
    Result<bool, ConfigError> loadThemes(const std::filesystem::path& themes_path);
    Result<bool, ConfigError> loadRecipe(const std::filesystem::path& recipe_path);

    std::filesystem::path config_dir_;
    std::map<std::string, ThemeContext> themes_;
    StoryRecipe recipe_;
};

} // namespace littletales
