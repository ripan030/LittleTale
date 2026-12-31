#pragma once

#include <string>
#include <vector>

namespace littletales {

// One entry of config/themes.json
struct ThemeContext {
    std::string id;
    std::string display_name;
    std::string setting_hint;
    std::string tone;
};

// config/story_recipe.json
struct StoryRecipe {
    std::string recipe_version;  // Also selects the prompts/ folder
    std::string word_count_range = "160-190";  // Of a chapter. A guide, never enforced
    std::vector<std::string> safety_rules;
    // Counted in the log, for information only
    int max_sentence_words = 10;
    int max_choice_words = 6;
    int min_spoken_lines = 2;
};

enum class ConfigError {
    None,
    FileNotFound,
    ParseError,
    SchemaValidationError
};

} // namespace littletales
