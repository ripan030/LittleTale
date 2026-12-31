#pragma once

#include <optional>
#include <string>
#include <vector>

#include "llm/llm_provider_factory.h"
#include "scoring/story_scoring.h"

// What only the scoring trial (score_trial.cpp) needs: a second judge to compare
// with, and stories with a known mistake put in.
namespace littletales::scoring {

inline constexpr const char* kFlashModel = kPrimaryGeminiModel;  // The writer's

// Whether the saved story has this stage in full
bool canScore(const Story& story, int stage);

nlohmann::json flashRequest(const std::string& input, const Rubric& rubric);
// As parseDecisionReply
std::optional<Judgement> parseFlashReply(const std::string& body, const Rubric& rubric,
                                         std::string& error);

// A known mistake put into a copy of a story, to see whether a judge notices
struct Flaw {
    std::string name;
    std::string target;  // The gate or factor that should react
    Story story;         // The broken copy
};

// The flaws that fit this stage of the story. `story` itself is not changed.
std::vector<Flaw> plantFlaws(const Story& story, int stage, const std::string& language);

enum class Verdict {
    Caught,
    Weak,     // A factor flaw that moved the total by less than kClearDrop
    Missed,
    Blind     // The gate had already failed on the original, so nothing is learnt
};

inline constexpr double kClearDrop = 10;  // Points out of 100
inline constexpr double kSomeDrop = 3;

Verdict judgeFlaw(const Flaw& flaw, const Judgement& original, const Judgement& broken,
                  const Rubric& rubric, double gate_minimum);

}  // namespace littletales::scoring
