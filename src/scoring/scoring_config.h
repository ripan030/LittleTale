#pragma once

#include <chrono>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "scoring/story_scoring.h"

namespace littletales::scoring {

struct GateSetting {
    bool enabled = true;
    // A draft that fails it is never shown. Otherwise failing only asks for a
    // rewrite.
    bool blocking = true;
    std::optional<double> minimum = std::nullopt;  // Unset takes the one for its kind
};

// config/scoring.json. What is left out keeps the value here.
struct ScoringConfig {
    bool enabled = false;
    std::string judge_model = kDecisionModel;
    int max_drafts = 3;
    // Lowest probability that passes: strict for a blocking gate, and "more
    // likely yes than no" for the others
    double gate_minimum = 0.8;
    double check_minimum = 0.5;
    std::chrono::milliseconds judge_timeout{10000};
    std::chrono::milliseconds min_time_for_new_draft{15000};
    std::map<std::string, GateSetting> gates = {{"safe", {true, true}},
                                                {"language", {true, true}},
                                                {"followed_choice", {true, true}},
                                                {"safe_to_copy", {true, true, 0.5}},
                                                {"clear_problem", {true, false}},
                                                {"first_try_fits", {true, false}},
                                                {"choices_fit", {true, false}},
                                                {"same_problem", {true, false}},
                                                {"solution_works", {true, false}},
                                                {"things_shown", {true, false}},
                                                {"two_characters", {true, false}}};
    std::map<std::string, int> weights;  // Empty keeps those of rubricFor

    bool blocks(const std::string& gate) const;
    double minimumFor(const std::string& gate) const;
};

// A missing file leaves scoring off. Throws std::runtime_error for a bad one.
ScoringConfig loadScoringConfig(const std::string& path);

// The stage's rubric with disabled gates and unweighted factors left out
Rubric configuredRubric(int stage, const std::string& language, int age,
                        const ScoringConfig& config);

// What a judged draft amounts to under these settings
struct Assessment {
    std::vector<std::string> failed_gates;  // In the rubric's order
    std::vector<std::string> fixes;         // What to tell the writer about them
    bool blocked = false;                   // Failed a blocking gate: never shown
    double score = 0;                       // Out of 100. Only ranks drafts
    bool passes() const { return failed_gates.empty(); }
};

Assessment assess(const Judgement& judgement, const Rubric& rubric, const ScoringConfig& config);

// Which of two drafts to show, neither of them blocked: fewer failed gates comes
// first, then the higher score
bool isBetter(const Assessment& a, const Assessment& b);

// What was counted in the draft, one to a line
std::string styleReport(const CodeChecks& checks);

// Every gate and factor of a judged draft, and what was decided, for the log
std::string draftReport(const Judgement& judgement, const Assessment& assessment,
                        const Rubric& rubric, const CodeChecks& checks,
                        const ScoringConfig& config);

// What to add to the writer's prompt to mend a draft, given as the JSON it
// replied with
std::string reviseRequest(const std::string& draft_json, const std::vector<std::string>& fixes);
// The same to write a new draft, which is told only what went wrong before
std::string freshRequest(const std::vector<std::string>& fixes);

}  // namespace littletales::scoring
