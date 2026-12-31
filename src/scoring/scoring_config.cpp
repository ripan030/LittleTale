#include "scoring/scoring_config.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <set>
#include <stdexcept>

namespace littletales::scoring {

using nlohmann::json;

namespace {

void require(bool ok, const std::string& what) {
    if (!ok) throw std::runtime_error("scoring.json: " + what);
}

// A mistyped key would otherwise be ignored without a word
void onlyKeys(const json& object, const std::set<std::string>& known, const std::string& where) {
    require(object.is_object(), where + " must be an object");
    for (const auto& [key, value] : object.items()) {
        require(known.count(key) != 0, "unknown setting '" + key + "' in " + where);
    }
}

void readBool(const json& object, const char* key, bool& out) {
    if (!object.contains(key)) return;
    require(object[key].is_boolean(), std::string(key) + " must be true or false");
    out = object[key].get<bool>();
}

double number(const json& value, const std::string& name, double low, double high) {
    require(value.is_number() && value.get<double>() >= low && value.get<double>() <= high,
            name + " must be a number from " + std::to_string(static_cast<long>(low)) + " to " +
                std::to_string(static_cast<long>(high)));
    return value.get<double>();
}

// More than this at once and a revision mends one thing and breaks another
constexpr std::size_t kFixesPerDraft = 2;

std::string bullets(const std::vector<std::string>& lines, std::size_t most) {
    std::string out;
    for (std::size_t i = 0; i < lines.size() && i < most; ++i) {
        out += "- " + lines[i] + "\n";
    }
    return out;
}

}  // namespace

ScoringConfig loadScoringConfig(const std::string& path) {
    ScoringConfig config;
    std::ifstream file(path);
    if (!file.is_open()) return config;

    const json doc = json::parse(file, nullptr, false);
    require(!doc.is_discarded(), "is not valid JSON");
    onlyKeys(doc, {"enabled", "judge_model", "max_drafts", "gate_minimum", "check_minimum",
                   "judge_timeout_ms", "min_time_for_new_draft_ms", "gates", "weights"}, "the file");

    readBool(doc, "enabled", config.enabled);
    if (doc.contains("judge_model")) {
        require(doc["judge_model"].is_string() &&
                    doc["judge_model"].get<std::string>().rfind("gemini-decision", 0) == 0,
                "judge_model must be a Gemini decision model");
        config.judge_model = doc["judge_model"].get<std::string>();
    }
    if (doc.contains("max_drafts")) {
        config.max_drafts = static_cast<int>(number(doc["max_drafts"], "max_drafts", 1, 10));
    }
    if (doc.contains("gate_minimum")) {
        config.gate_minimum = number(doc["gate_minimum"], "gate_minimum", 0, 1);
    }
    if (doc.contains("check_minimum")) {
        config.check_minimum = number(doc["check_minimum"], "check_minimum", 0, 1);
    }
    const auto milliseconds = [&doc](const char* key, std::chrono::milliseconds& out) {
        if (!doc.contains(key)) return;
        out = std::chrono::milliseconds(static_cast<long>(number(doc[key], key, 1, 600000)));
    };
    milliseconds("judge_timeout_ms", config.judge_timeout);
    milliseconds("min_time_for_new_draft_ms", config.min_time_for_new_draft);

    if (doc.contains("gates")) {
        std::set<std::string> known;
        for (const auto& [key, setting] : config.gates) known.insert(key);
        onlyKeys(doc["gates"], known, "gates");
        for (const auto& [key, gate] : doc["gates"].items()) {
            onlyKeys(gate, {"enabled", "blocking", "minimum"}, "gate " + key);
            readBool(gate, "enabled", config.gates[key].enabled);
            readBool(gate, "blocking", config.gates[key].blocking);
            if (gate.contains("minimum")) {
                config.gates[key].minimum = number(gate["minimum"], key + " minimum", 0, 1);
            }
        }
    }
    if (doc.contains("weights")) {
        onlyKeys(doc["weights"], {"logic", "easy_language", "flow", "charm", "child_role",
                                  "choices", "ending"}, "weights");
        for (const auto& [key, weight] : doc["weights"].items()) {
            config.weights[key] = static_cast<int>(number(weight, key, 0, 1000));
        }
    }
    for (int stage : {1, 2}) {
        require(!configuredRubric(stage, "English", 5, config).factors.empty(),
                "every factor of a stage has weight 0");
    }
    return config;
}

Rubric configuredRubric(int stage, const std::string& language, int age,
                        const ScoringConfig& config) {
    Rubric rubric = rubricFor(stage, language, age);
    auto& gates = rubric.gates;
    gates.erase(std::remove_if(gates.begin(), gates.end(),
                               [&config](const Gate& gate) {
                                   const auto found = config.gates.find(gate.key);
                                   return found != config.gates.end() && !found->second.enabled;
                               }),
                gates.end());
    for (auto& factor : rubric.factors) {
        const auto found = config.weights.find(factor.key);
        if (found != config.weights.end()) factor.weight = found->second;
    }
    auto& factors = rubric.factors;
    factors.erase(std::remove_if(factors.begin(), factors.end(),
                                 [](const Factor& factor) { return factor.weight == 0; }),
                  factors.end());
    return rubric;
}

bool ScoringConfig::blocks(const std::string& gate) const {
    const auto found = gates.find(gate);
    return found == gates.end() || found->second.blocking;
}

double ScoringConfig::minimumFor(const std::string& gate) const {
    const auto found = gates.find(gate);
    if (found != gates.end() && found->second.minimum) return *found->second.minimum;
    return blocks(gate) ? gate_minimum : check_minimum;
}

Assessment assess(const Judgement& judgement, const Rubric& rubric, const ScoringConfig& config) {
    Assessment result;
    result.score = totalScore(judgement, rubric);
    for (const auto& gate : rubric.gates) {
        if (judgement.gates.at(gate.key) >= config.minimumFor(gate.key)) continue;
        result.failed_gates.push_back(gate.key);
        result.fixes.push_back(gate.fix);
        result.blocked = result.blocked || config.blocks(gate.key);
    }
    return result;
}

bool isBetter(const Assessment& a, const Assessment& b) {
    if (a.failed_gates.size() != b.failed_gates.size()) {
        return a.failed_gates.size() < b.failed_gates.size();
    }
    return a.score > b.score;
}

std::string styleReport(const CodeChecks& checks) {
    std::string out = "Style notes, for information only:" +
                      std::string(checks.problems.empty() ? " none" : "") + "\n";
    for (const auto& problem : checks.problems) out += "  - " + problem + "\n";
    return out;
}

std::string draftReport(const Judgement& judgement, const Assessment& assessment,
                        const Rubric& rubric, const CodeChecks& checks,
                        const ScoringConfig& config) {
    char line[160];
    std::string out = "Gates (probability, and the least that passes):\n";
    for (const auto& gate : rubric.gates) {
        const double probability = judgement.gates.at(gate.key);
        const double minimum = config.minimumFor(gate.key);
        std::snprintf(line, sizeof line, "  %-4s %-16s %.2f of %.2f%s\n",
                      probability < minimum ? "FAIL" : "pass", gate.key.c_str(), probability,
                      minimum, config.blocks(gate.key) ? "  (blocking)" : "");
        out += line;
    }

    out += "Factors (level out of 5, points earned of weight):\n";
    int weights = 0;
    for (const auto& factor : rubric.factors) weights += factor.weight;
    for (const auto& factor : rubric.factors) {
        const double level = judgement.factors.at(factor.key);
        std::snprintf(line, sizeof line, "  %-16s %.2f   %5.1f of %.1f\n", factor.key.c_str(),
                      level + 1, level / (kLevels - 1) * factor.weight * 100 / weights,
                      factor.weight * 100.0 / weights);
        out += line;
    }
    std::snprintf(line, sizeof line, "Score %.1f, used only to choose between drafts\n",
                  assessment.score);
    out += line + styleReport(checks);
    return out + "Decision: " +
           (assessment.blocked    ? "blocked, a blocking gate failed"
            : assessment.passes() ? "accepted, every gate passed"
                                  : "wants a rewrite, a gate failed") +
           "\n";
}

std::string reviseRequest(const std::string& draft_json, const std::vector<std::string>& fixes) {
    return "\n\nYOUR PREVIOUS DRAFT:\n" + draft_json +
           "\n\nREVISE THIS DRAFT. A careful reader found this:\n" + bullets(fixes, kFixesPerDraft) +
           "Mend the plan first, so that this can no longer happen. Then change the story to "
           "match the new plan, even if whole events must change. Keep what still fits. Return the "
           "complete JSON again.\n";
}

std::string freshRequest(const std::vector<std::string>& fixes) {
    if (fixes.empty()) return "";
    return "\n\nSTART AFRESH. An earlier attempt had these problems:\n" + bullets(fixes, fixes.size()) +
           "Make a new plan that avoids them all.\n";
}

}  // namespace littletales::scoring
