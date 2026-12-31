#include "prompt_builder.h"
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace littletales {

PromptBuilder::PromptBuilder(const std::string& prompts_dir, StoryRecipe recipe)
    : recipe_(std::move(recipe)) {
    const std::string version_path = prompts_dir + "/" + recipe_.recipe_version;
    intro_template_ = loadFile(version_path + "/introduction.txt");
    continuation_template_ = loadFile(version_path + "/continuation.txt");
}

std::string PromptBuilder::loadFile(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) {
        throw std::runtime_error("PromptBuilder failed to open file: " + filepath);
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

std::string PromptBuilder::renderTemplate(
    std::string tpl,
    const std::unordered_map<std::string, std::string>& variables) {
    for (const auto& [key, value] : variables) {
        std::string placeholder = "{{" + key + "}}";
        size_t pos = 0;
        while ((pos = tpl.find(placeholder, pos)) != std::string::npos) {
            tpl.replace(pos, placeholder.length(), value);
            pos += value.length();
        }
    }
    return tpl;
}

std::string PromptBuilder::formatSafetyRules() const {
    std::string formatted;
    const auto& rules = recipe_.safety_rules;
    for (size_t i = 0; i < rules.size(); ++i) {
        if (i > 0) formatted += "\n- ";
        formatted += rules[i];
    }
    return formatted;
}

std::string PromptBuilder::formatFavourites(const ChildProfile& profile) {
    std::string formatted;
    for (const auto& favourite : profile.favourites) {
        formatted += (formatted.empty() ? "" : "; ") + favourite;
    }
    return formatted.empty() ? "none given" : formatted;
}

std::string PromptBuilder::formatEarlierStories(const std::vector<std::string>& summaries) {
    std::string formatted;
    for (const auto& summary : summaries) {
        formatted += (formatted.empty() ? "- " : "\n- ") + summary;
    }
    return formatted.empty() ? "- None yet" : formatted;
}

std::string PromptBuilder::buildStage1Prompt(
    const ChildProfile& profile,
    const ThemeContext& theme,
    const std::vector<std::string>& earlier_stories,
    const std::string& story_idea) const {
    std::unordered_map<std::string, std::string> vars = {
        {"CHILD_NAME", profile.name},
        {"CHILD_AGE", std::to_string(profile.age)},
        {"CHILD_PRONOUN", profile.pronoun.empty() ? "not given" : profile.pronoun},
        {"LANGUAGE", profile.language},
        {"THEME_NAME", theme.display_name},
        {"THEME_SETTING", theme.setting_hint},
        {"THEME_TONE", theme.tone},
        {"CHILD_FAVOURITES", formatFavourites(profile)},
        {"EARLIER_STORIES", formatEarlierStories(earlier_stories)},
        {"STORY_IDEA", story_idea},
        {"WORD_COUNT_RANGE", recipe_.word_count_range},
        {"SAFETY_RULES_BULLETS", formatSafetyRules()}
    };

    return renderTemplate(intro_template_, vars);
}

std::string PromptBuilder::buildStage2Prompt(
    const ChildProfile& profile,
    const ThemeContext& theme,
    const Story& story) const {
    const Choice* choice = story.selectedChoice();
    if (!choice) {
        throw std::invalid_argument("Stage 2 prompt needs a story with a selected choice.");
    }

    std::string prev_chapters_text;
    for (const auto& ch : story.chapters) {
        const nlohmann::json chapter = ch;
        prev_chapters_text += "Chapter " + std::to_string(ch.chapter_number) +
                              ": " + ch.title + "\n" +
                              chapter["content"].get<std::string>() + "\n\n";
    }

    std::unordered_map<std::string, std::string> vars = {
        {"CHILD_NAME", profile.name},
        {"CHILD_AGE", std::to_string(profile.age)},
        {"CHILD_PRONOUN", profile.pronoun.empty() ? "not given" : profile.pronoun},
        {"LANGUAGE", profile.language},
        {"THEME_NAME", theme.display_name},
        {"THEME_SETTING", theme.setting_hint},
        {"THEME_TONE", theme.tone},
        {"CHILD_FAVOURITES", formatFavourites(profile)},
        {"STORY_TITLE", story.title},
        {"CHARACTERS_JSON", nlohmann::json(story.characters).dump()},
        {"PREVIOUS_CHAPTERS_TEXT", prev_chapters_text},
        {"SELECTED_CHOICE_ID", choice->choice_id},
        {"SELECTED_CHOICE_TEXT", choice->label},
        {"BRANCH_OUTLINE_JSON", nlohmann::json(choice->branch_outline).dump()},
        {"WORD_COUNT_RANGE", recipe_.word_count_range},
        {"SAFETY_RULES_BULLETS", formatSafetyRules()}
    };

    return renderTemplate(continuation_template_, vars);
}

} // namespace littletales
