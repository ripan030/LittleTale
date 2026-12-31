#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <unordered_map>
#include <vector>
#include "config/story_recipe.h"
#include "profile/profile_types.h"
#include "story/story_types.h"

namespace littletales {

class PromptBuilder {
public:
    // Loads the templates in prompts_dir/<recipe.recipe_version>.
    PromptBuilder(const std::string& prompts_dir, StoryRecipe recipe);

    std::string buildStage1Prompt(
        const ChildProfile& profile,
        const ThemeContext& theme,
        // Summaries of stories the child has had, so that this one differs
        const std::vector<std::string>& earlier_stories = {},
        // What the story is to be about, as a section of its own. The writer
        // chooses when it is empty.
        const std::string& story_idea = {}) const;

    std::string buildStage2Prompt(
        const ChildProfile& profile,
        const ThemeContext& theme,
        const Story& story) const;  // Must have a selected choice

    const std::string& getVersion() const { return recipe_.recipe_version; }

private:
    StoryRecipe recipe_;
    std::string intro_template_;
    std::string continuation_template_;

    static std::string loadFile(const std::string& filepath);
    static std::string renderTemplate(
        std::string tpl,
        const std::unordered_map<std::string, std::string>& variables);
    std::string formatSafetyRules() const;
    static std::string formatFavourites(const ChildProfile& profile);
    static std::string formatEarlierStories(const std::vector<std::string>& summaries);
};

} // namespace littletales
