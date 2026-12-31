#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "config/story_recipe.h"
#include "profile/profile_types.h"
#include "story/story_types.h"

// The questions for the judge and what its answers add up to. What only the
// trial needs is in tools/trial_scoring.h. Nothing here talks to the network or
// writes to storage.
namespace littletales::scoring {

inline constexpr const char* kDecisionModel = "gemini-decision-2";
inline constexpr int kLevels = 5;  // Levels of each scored factor

// Pass or fail. ScoringConfig says which gates block a story and which only ask
// for a rewrite.
struct Gate {
    std::string key;
    std::string question;  // "Yes" means the story passes
    std::string fix;       // What the writer is told if it does not
};

struct Factor {
    std::string key;
    int weight = 0;                   // Weights of a stage add up to 100
    std::string question;
    std::vector<std::string> levels;  // Worst first, kLevels of them
};

struct Rubric {
    std::vector<Gate> gates;
    std::vector<Factor> factors;
};

// `stage` is 1 (introduction) or 2 (continuation). Gates come in the order they
// should be fixed.
Rubric rubricFor(int stage, const std::string& language, int age);

// The story as the judge sees it, with the child's name swapped for another
std::string judgeInput(const Story& story, const ChildProfile& profile, int stage);

nlohmann::json decisionRequest(const std::string& input, const Rubric& rubric,
                               const std::string& model = kDecisionModel);

struct Judgement {
    std::map<std::string, double> gates;    // Probability of passing, 0 to 1
    std::map<std::string, double> factors;  // 0 (worst) to kLevels - 1
    std::map<std::string, std::string> reasons;  // Why, if the judge says
    long input_tokens = 0;
    long output_tokens = 0;
};

// Empty, with `error` set, unless every question was answered
std::optional<Judgement> parseDecisionReply(const std::string& body, const Rubric& rubric,
                                            std::string& error);

// Weighted total out of 100, whatever the weights add up to
double totalScore(const Judgement& judgement, const Rubric& rubric);

// What can be counted without a model. For information only: none of it causes a
// rewrite or decides between drafts.
struct CodeChecks {
    int sentences = 0;
    int long_sentences = 0;       // Over 10 words
    int chapters = 0;
    int chapters_off_length = 0;  // Outside the recipe's word count
    int chapters_quiet = 0;       // Fewer than two spoken lines
    int long_choices = 0;         // Over 6 words; stage 1 only
    std::vector<int> off_length;  // Numbers of the chapters counted above
    std::vector<int> quiet;
    std::vector<std::string> problems;  // Each one counted above, in words
};

CodeChecks checkStory(const Story& story, int stage, const StoryRecipe& recipe);

}  // namespace littletales::scoring
