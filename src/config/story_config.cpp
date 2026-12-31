#include "config/story_config.h"
#include <fstream>
#include <nlohmann/json.hpp>
#include <utility>

namespace littletales {

using json = nlohmann::json;

StoryConfig::StoryConfig(std::filesystem::path config_dir)
    : config_dir_(std::move(config_dir)) {}

Result<bool, ConfigError> StoryConfig::load() {
    themes_.clear();

    auto themes_res = loadThemes(config_dir_ / "themes.json");
    if (!themes_res.ok) {
        return themes_res;
    }

    auto recipe_res = loadRecipe(config_dir_ / "story_recipe.json");
    if (!recipe_res.ok) {
        themes_.clear();
        return recipe_res;
    }

    return Result<bool, ConfigError>::success(true);
}

Result<bool, ConfigError> StoryConfig::loadThemes(const std::filesystem::path& themes_path) {
    std::ifstream file(themes_path);
    if (!file.is_open()) {
        return Result<bool, ConfigError>::failure(
            ConfigError::FileNotFound,
            "Could not open themes config: " + themes_path.string());
    }

    json doc;
    try {
        file >> doc;
    } catch (const json::parse_error& e) {
        return Result<bool, ConfigError>::failure(
            ConfigError::ParseError,
            std::string("JSON parse error in themes.json: ") + e.what());
    }

    if (!doc.is_object() || doc.empty()) {
        return Result<bool, ConfigError>::failure(
            ConfigError::SchemaValidationError,
            "themes.json must be a non-empty JSON object keyed by theme id.");
    }

    for (const auto& [key, item] : doc.items()) {
        if (!item.is_object() ||
            !item.contains("id") || !item["id"].is_string() ||
            !item.contains("display_name") || !item["display_name"].is_string() ||
            !item.contains("setting_hint") || !item["setting_hint"].is_string() ||
            !item.contains("tone") || !item["tone"].is_string()) {
            return Result<bool, ConfigError>::failure(
                ConfigError::SchemaValidationError,
                "Theme entry '" + key + "' is missing required string fields (id, display_name, setting_hint, tone).");
        }

        ThemeContext theme{
            item["id"].get<std::string>(),
            item["display_name"].get<std::string>(),
            item["setting_hint"].get<std::string>(),
            item["tone"].get<std::string>()
        };

        if (theme.id != key) {
            return Result<bool, ConfigError>::failure(
                ConfigError::SchemaValidationError,
                "Theme key '" + key + "' does not match inner id '" + theme.id + "'.");
        }

        if (theme.display_name.empty() || theme.setting_hint.empty() || theme.tone.empty()) {
            return Result<bool, ConfigError>::failure(
                ConfigError::SchemaValidationError,
                "Theme '" + key + "' contains empty required fields.");
        }

        themes_.emplace(theme.id, std::move(theme));
    }

    return Result<bool, ConfigError>::success(true);
}

Result<bool, ConfigError> StoryConfig::loadRecipe(const std::filesystem::path& recipe_path) {
    std::ifstream file(recipe_path);
    if (!file.is_open()) {
        return Result<bool, ConfigError>::failure(
            ConfigError::FileNotFound,
            "Could not open story recipe config: " + recipe_path.string());
    }

    json doc;
    try {
        file >> doc;
    } catch (const json::parse_error& e) {
        return Result<bool, ConfigError>::failure(
            ConfigError::ParseError,
            std::string("JSON parse error in story_recipe.json: ") + e.what());
    }

    if (!doc.is_object() ||
        !doc.contains("recipe_version") || !doc["recipe_version"].is_string() ||
        !doc.contains("word_count_range") || !doc["word_count_range"].is_string() ||
        !doc.contains("safety_rules") || !doc["safety_rules"].is_array()) {
        return Result<bool, ConfigError>::failure(
            ConfigError::SchemaValidationError,
            "story_recipe.json is missing required fields or has invalid field types.");
    }

    StoryRecipe parsed;
    parsed.recipe_version = doc["recipe_version"].get<std::string>();
    parsed.word_count_range = doc["word_count_range"].get<std::string>();

    // Optional: only counted in the log
    for (auto [key, value] : {std::pair<const char*, int*>{"max_sentence_words", &parsed.max_sentence_words},
                              {"max_choice_words", &parsed.max_choice_words},
                              {"min_spoken_lines", &parsed.min_spoken_lines}}) {
        if (!doc.contains(key)) continue;
        if (!doc[key].is_number_integer() || doc[key].get<int>() <= 0) {
            return Result<bool, ConfigError>::failure(
                ConfigError::SchemaValidationError,
                std::string(key) + " must be a positive integer.");
        }
        *value = doc[key].get<int>();
    }

    for (const auto& rule : doc["safety_rules"]) {
        if (!rule.is_string() || rule.get<std::string>().empty()) {
            return Result<bool, ConfigError>::failure(
                ConfigError::SchemaValidationError,
                "All entries in safety_rules must be non-empty strings.");
        }
        parsed.safety_rules.push_back(rule.get<std::string>());
    }

    if (parsed.safety_rules.empty()) {
        return Result<bool, ConfigError>::failure(
            ConfigError::SchemaValidationError,
            "story_recipe.json must define at least one safety rule.");
    }

    recipe_ = std::move(parsed);
    return Result<bool, ConfigError>::success(true);
}

std::vector<ThemeContext> StoryConfig::getAllThemes() const {
    std::vector<ThemeContext> result;
    result.reserve(themes_.size());
    for (const auto& [_, theme] : themes_) {
        result.push_back(theme);
    }
    return result;
}

std::optional<ThemeContext> StoryConfig::getThemeById(const std::string& theme_id) const {
    auto it = themes_.find(theme_id);
    if (it == themes_.end()) {
        return std::nullopt;
    }
    return it->second;
}

} // namespace littletales
