// Scoring trial: judges the saved stories and prints statistics. The library is
// read through a temporary copy, so nothing is ever written to it.

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <sqlite3.h>
#include <unistd.h>

#include "app/app_context.h"
#include "config/story_config.h"
#include "llm/curl_session.h"
#include "llm/http_post.h"
#include "repository/sqlite_story_repo.h"
#include "scoring/scoring_config.h"
#include "trial_scoring.h"

using namespace littletales;
using namespace littletales::scoring;

namespace {

constexpr const char* kUsage =
    "Usage: score_trial [options]\n"
    "  --db PATH         Library to read (default: the app's own)\n"
    "  --judge NAME      decision, flash or both (default)\n"
    "  --limit N         Only the N newest stories\n"
    "  --gate N          Lowest probability that passes a blocking gate (default: scoring.json)\n"
    "  --check N         The same for the others, unless a gate has its own minimum\n"
    "  --flaws           Also judge copies with a known mistake put in (more calls)\n"
    "  --dry-run         Count style notes only; send nothing\n"
    "Needs GEMINI_API_KEY unless --dry-run. Story text is sent to Google, with the\n"
    "child's name swapped for a made-up one.\n";

// USD per million tokens
struct Price {
    double input;
    double output;
};
const std::map<std::string, Price> kPrices = {{"decision", {0.10, 0.0}},
                                              {"flash", {0.30, 2.50}}};

struct Options {
    std::string db;
    std::vector<std::string> judges = {"decision", "flash"};
    int limit = 0;
    std::optional<double> gate;  // Unset keeps scoring.json's
    std::optional<double> check;
    bool dry_run = false;
    bool flaws = false;
};

Options parse(int argc, char* argv[]) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const auto value = [&]() -> std::string {
            if (++i >= argc) throw std::invalid_argument(arg + " needs a value");
            return argv[i];
        };
        if (arg == "--db") {
            options.db = value();
        } else if (arg == "--judge") {
            const std::string judge = value();
            if (judge == "decision" || judge == "flash") {
                options.judges = {judge};
            } else if (judge != "both") {
                throw std::invalid_argument("Unknown judge: " + judge);
            }
        } else if (arg == "--limit") {
            options.limit = std::stoi(value());
        } else if (arg == "--gate") {
            options.gate = std::stod(value());
        } else if (arg == "--check") {
            options.check = std::stod(value());
        } else if (arg == "--flaws") {
            options.flaws = true;
        } else if (arg == "--dry-run") {
            options.dry_run = true;
        } else {
            throw std::invalid_argument("Unknown option: " + arg);
        }
    }
    return options;
}

// A private copy of the library, removed afterwards
class LibraryCopy {
public:
    explicit LibraryCopy(const std::string& source) {
        if (!std::filesystem::is_regular_file(source)) {
            throw std::runtime_error("No library at " + source);
        }
        std::string dir =
            (std::filesystem::temp_directory_path() / "score-trial-XXXXXX").string();
        if (!mkdtemp(dir.data())) throw std::runtime_error("Cannot make a temporary folder");
        dir_ = dir;
        path_ = dir_ + "/library.db";

        sqlite3* from = nullptr;
        sqlite3* to = nullptr;
        bool copied = false;
        if (sqlite3_open_v2(source.c_str(), &from, SQLITE_OPEN_READONLY, nullptr) == SQLITE_OK &&
            sqlite3_open(path_.c_str(), &to) == SQLITE_OK) {
            sqlite3_busy_timeout(from, 5000);
            if (sqlite3_backup* backup = sqlite3_backup_init(to, "main", from, "main")) {
                const int stepped = sqlite3_backup_step(backup, -1);
                copied = sqlite3_backup_finish(backup) == SQLITE_OK && stepped == SQLITE_DONE;
            }
        }
        sqlite3_close(from);
        sqlite3_close(to);
        if (!copied) {
            std::filesystem::remove_all(dir_);
            throw std::runtime_error("Cannot read the library at " + source);
        }
    }
    ~LibraryCopy() {
        std::error_code ignored;
        std::filesystem::remove_all(dir_, ignored);
    }
    const std::string& path() const { return path_; }

private:
    std::string dir_;
    std::string path_;
};

// One line per question the judge explained. Model text must not steer the terminal.
std::string explain(const std::string& judge, const Judgement& judgement) {
    std::string out;
    for (auto [key, reason] : judgement.reasons) {
        for (char& c : reason) {
            if (std::iscntrl(static_cast<unsigned char>(c))) c = ' ';
        }
        const auto gate = judgement.gates.find(key);
        const std::string answer =
            gate != judgement.gates.end()
                ? (gate->second > 0.5 ? "pass" : "FAIL")
                : std::to_string(std::lround(judgement.factors.at(key)) + 1) + "/" +
                      std::to_string(kLevels);
        out += "    " + judge + " " + key + " " + answer + ": " + reason + "\n";
    }
    return out;
}

struct Outcome {
    std::optional<Judgement> judgement;
    std::string error;
    long latency_ms = 0;
};

Outcome judge(const std::string& name, const std::string& key, const std::string& input,
              const Rubric& rubric, const std::string& decision_model) {
    const std::string base = kGeminiApiUrl;
    const bool decision = name == "decision";
    const std::string url =
        decision ? base + "decisions" : base + "models/" + kFlashModel + ":generateContent";
    const std::string body =
        (decision ? decisionRequest(input, rubric, decision_model) : flashRequest(input, rubric))
            .dump();

    HttpReply reply;
    for (int attempt = 1; attempt <= 4; ++attempt) {
        reply = postJson(url, key, body, std::chrono::seconds(60));
        if (!isRetryable(reply.error)) break;
        if (attempt < 4) std::this_thread::sleep_for(std::chrono::seconds(10 * attempt));
    }
    if (reply.error == LLMErrorKind::KeyRejected) {
        throw std::runtime_error("The API key was not accepted.");
    }

    Outcome outcome;
    outcome.latency_ms = reply.latency_ms;
    if (reply.error != LLMErrorKind::None) {
        outcome.error = reply.message;
    } else {
        outcome.judgement = decision ? parseDecisionReply(reply.body, rubric, outcome.error)
                                     : parseFlashReply(reply.body, rubric, outcome.error);
    }
    return outcome;
}

// What one judge said about one stage, over all stories
struct Tally {
    std::vector<double> totals;
    std::map<std::string, double> factor_sums;
    std::map<std::string, int> gate_failures;
    int rejected = 0;  // Failed at least one gate
    int errors = 0;
    long latency_ms = 0;
    long input_tokens = 0;
    long output_tokens = 0;
};

double mean(const std::vector<double>& values) {
    double sum = 0;
    for (double v : values) sum += v;
    return values.empty() ? 0 : sum / values.size();
}

// Pearson's r; NaN when either side never varies
double correlation(const std::vector<double>& a, const std::vector<double>& b) {
    const double mean_a = mean(a);
    const double mean_b = mean(b);
    double both = 0, only_a = 0, only_b = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        both += (a[i] - mean_a) * (b[i] - mean_b);
        only_a += (a[i] - mean_a) * (a[i] - mean_a);
        only_b += (b[i] - mean_b) * (b[i] - mean_b);
    }
    return both / std::sqrt(only_a * only_b);
}

// How one judge did on one kind of flaw, over all stories
struct FlawTally {
    std::map<Verdict, int> verdicts;
    double drop = 0;  // Summed over the judged copies
    int judged = 0;
};

const char* word(Verdict verdict) {
    switch (verdict) {
        case Verdict::Caught: return "caught";
        case Verdict::Weak:   return "weak";
        case Verdict::Missed: return "MISSED";
        case Verdict::Blind:  return "blind";
    }
    return "";
}

// Judges each broken copy and prints how it compares with the original
void tryFlaws(const ScoringConfig& scoring, const std::string& name, const std::string& key,
              const Story& story, const ChildProfile& profile, int stage,
              const Rubric& rubric, const Judgement& original,
              std::map<std::pair<std::string, std::string>, FlawTally>& tallies) {
    for (const Flaw& flaw : plantFlaws(story, stage, profile.language)) {
        // A switched off gate or factor cannot react
        if (!original.gates.count(flaw.target) && !original.factors.count(flaw.target)) continue;
        const Outcome outcome = judge(name, key, judgeInput(flaw.story, profile, stage), rubric,
                                      scoring.judge_model);
        std::printf("    %-8s %-16s ", name.c_str(), flaw.name.c_str());
        if (!outcome.judgement) {
            std::printf("error: %s\n", outcome.error.c_str());
            continue;
        }
        const Judgement& broken = *outcome.judgement;
        const Verdict verdict = judgeFlaw(flaw, original, broken, rubric,
                                          scoring.minimumFor(flaw.target));
        const double before = totalScore(original, rubric);
        const double after = totalScore(broken, rubric);

        FlawTally& tally = tallies[{name, flaw.name}];
        ++tally.verdicts[verdict];
        tally.drop += before - after;
        ++tally.judged;

        std::printf("%-7s total %5.1f -> %5.1f", word(verdict), before, after);
        if (original.gates.count(flaw.target)) {
            std::printf("   %s %.2f -> %.2f", flaw.target.c_str(), original.gates.at(flaw.target),
                        broken.gates.at(flaw.target));
        } else {
            std::printf("   %s %.1f -> %.1f", flaw.target.c_str(),
                        original.factors.at(flaw.target) + 1,
                        broken.factors.at(flaw.target) + 1);
        }
        std::printf("\n");
        std::fflush(stdout);
    }
}

void printFlaws(const std::map<std::pair<std::string, std::string>, FlawTally>& tallies) {
    if (tallies.empty()) return;
    std::printf("\nPlanted flaws (weak: the total fell %.0f to %.0f points; blind: the gate failed "
                "on the original)\n",
                kSomeDrop, kClearDrop);
    std::printf("  %-8s %-16s %6s %5s %7s %6s %10s\n", "judge", "flaw", "caught", "weak",
                "missed", "blind", "mean drop");
    for (const auto& [which, tally] : tallies) {
        const auto count = [&tally = tally](Verdict verdict) {
            const auto found = tally.verdicts.find(verdict);
            return found == tally.verdicts.end() ? 0 : found->second;
        };
        std::printf("  %-8s %-16s %6d %5d %7d %6d %10.1f\n", which.first.c_str(),
                    which.second.c_str(), count(Verdict::Caught), count(Verdict::Weak),
                    count(Verdict::Missed), count(Verdict::Blind), tally.drop / tally.judged);
    }
}

std::vector<Story> loadStories(const IStoryRepository& repository, int limit,
                               std::map<int64_t, ChildProfile>& profiles) {
    const auto children = repository.listChildProfiles();
    if (!children.ok) throw std::runtime_error(children.message);

    std::set<int64_t> ids;
    for (const auto& child : children.value) {
        profiles[child.id] = child;
        for (const auto& list : {repository.getCompletedStoriesByChild(child.id),
                                 repository.getRecoverableStories(child.id)}) {
            if (!list.ok) throw std::runtime_error(list.message);
            for (const auto& summary : list.value) ids.insert(summary.id);
        }
    }

    std::vector<Story> stories;
    for (auto id = ids.rbegin(); id != ids.rend(); ++id) {
        const auto found = repository.getStoryById(*id);
        if (!found.ok) throw std::runtime_error(found.message);
        if (!found.value || !canScore(*found.value, 1)) continue;
        stories.push_back(*found.value);
        if (limit > 0 && static_cast<int>(stories.size()) == limit) break;
    }
    std::reverse(stories.begin(), stories.end());
    return stories;
}

void printSummary(const std::map<std::string, Tally>& tallies) {
    for (const auto& [name, tally] : tallies) {
        const std::size_t n = tally.totals.size();
        std::printf("\n%s: %zu judged, %d failed calls\n", name.c_str(), n, tally.errors);
        if (n == 0) continue;
        const auto [low, high] = std::minmax_element(tally.totals.begin(), tally.totals.end());
        std::printf("  score      mean %.1f, lowest %.1f, highest %.1f\n", mean(tally.totals),
                    *low, *high);
        std::printf("  gate fails %d of %zu", tally.rejected, n);
        for (const auto& [gate, count] : tally.gate_failures) {
            std::printf("  %s=%d", gate.c_str(), count);
        }
        std::printf("\n  factors (mean out of %d):", kLevels);
        for (const auto& [factor, sum] : tally.factor_sums) {
            std::printf("  %s=%.1f", factor.c_str(), sum / n + 1);
        }
        const std::string judge = name.substr(0, name.find(' '));
        const Price price = kPrices.at(judge);
        std::printf("\n  per call   %.1f s, %ld tokens in, %ld out, about $%.5f\n",
                    tally.latency_ms / 1000.0 / n, tally.input_tokens / static_cast<long>(n),
                    tally.output_tokens / static_cast<long>(n),
                    (tally.input_tokens * price.input + tally.output_tokens * price.output) /
                        1e6 / n);
    }
}

int run(const Options& options) {
    const char* key_value = std::getenv("GEMINI_API_KEY");
    const std::string key = key_value ? key_value : "";
    if (!options.dry_run && key.empty()) {
        throw std::runtime_error("GEMINI_API_KEY is not set (or use --dry-run).");
    }

    StoryConfig config(std::string(PROJECT_ROOT_DIR) + "/config");
    const auto loaded = config.load();
    if (!loaded.ok) throw std::runtime_error(loaded.message);
    const StoryRecipe recipe = config.getStoryRecipe();
    ScoringConfig scoring =
        loadScoringConfig(std::string(PROJECT_ROOT_DIR) + "/config/scoring.json");
    if (options.gate) scoring.gate_minimum = *options.gate;
    if (options.check) scoring.check_minimum = *options.check;

    const std::string source =
        options.db.empty() ? optionsFromEnvironment(false).db_path : options.db;
    const LibraryCopy copy(source);
    const SqliteStoryRepository repository(copy.path());
    std::map<int64_t, ChildProfile> profiles;
    const auto stories = loadStories(repository, options.limit, profiles);
    std::printf("Library: %s (%zu stories)\n", source.c_str(), stories.size());
    if (stories.empty()) return 0;

    const CurlSession curl;
    std::map<std::string, Tally> tallies;  // Keyed by "judge stage N"
    // Totals of both judges for the same draft, to see how far they agree
    std::map<int, std::pair<std::vector<double>, std::vector<double>>> pairs;
    CodeChecks sum;
    int drafts = 0;
    int copies = 0;
    std::map<std::pair<std::string, std::string>, FlawTally> flaw_tallies;

    std::printf("\n%-6s %-5s %-24s", "story", "stage", "style notes");
    if (!options.dry_run) {
        for (const auto& name : options.judges) std::printf(" %-22s", name.c_str());
    }
    std::printf("\n");

    for (const auto& story : stories) {
        const ChildProfile& profile = profiles.at(story.child_id);
        for (int stage = 1; stage <= 2; ++stage) {
            if (!canScore(story, stage)) continue;
            ++drafts;
            const CodeChecks checks = checkStory(story, stage, recipe);
            sum.sentences += checks.sentences;
            sum.long_sentences += checks.long_sentences;
            sum.chapters += checks.chapters;
            sum.chapters_off_length += checks.chapters_off_length;
            sum.chapters_quiet += checks.chapters_quiet;
            sum.long_choices += checks.long_choices;

            const std::string broken =
                "long=" + std::to_string(checks.long_sentences) +
                " len=" + std::to_string(checks.chapters_off_length) +
                " quiet=" + std::to_string(checks.chapters_quiet) +
                " choice=" + std::to_string(checks.long_choices);
            std::printf("%-6lld %-5d %-24s", static_cast<long long>(story.story_id), stage,
                        broken.c_str());
            std::fflush(stdout);
            if (options.flaws) {
                copies += static_cast<int>(plantFlaws(story, stage, profile.language).size());
            }
            if (options.dry_run) {
                std::printf("\n");
                continue;
            }

            const Rubric rubric = configuredRubric(stage, profile.language, profile.age, scoring);
            const std::string input = judgeInput(story, profile, stage);
            std::map<std::string, double> totals;
            std::string errors;
            std::string reasons;
            std::map<std::string, Judgement> originals;
            for (const auto& name : options.judges) {
                const Outcome outcome = judge(name, key, input, rubric, scoring.judge_model);
                Tally& tally = tallies[name + " stage " + std::to_string(stage)];
                if (!outcome.judgement) {
                    ++tally.errors;
                    errors += "  " + name + ": " + outcome.error + "\n";
                    std::printf(" %-22s", "error");
                    continue;
                }
                const Judgement& judgement = *outcome.judgement;
                const double total = totalScore(judgement, rubric);
                const auto failed = assess(judgement, rubric, scoring).failed_gates;
                totals[name] = total;
                originals.emplace(name, judgement);
                reasons += explain(name, judgement);
                tally.totals.push_back(total);
                for (const auto& [factor, value] : judgement.factors) {
                    tally.factor_sums[factor] += value;
                }
                for (const auto& gate : failed) ++tally.gate_failures[gate];
                if (!failed.empty()) ++tally.rejected;
                tally.latency_ms += outcome.latency_ms;
                tally.input_tokens += judgement.input_tokens;
                tally.output_tokens += judgement.output_tokens;

                char cell[64];
                std::snprintf(cell, sizeof cell, "%5.1f %s", total,
                              failed.empty() ? "" : ("FAIL " + failed.front()).c_str());
                std::printf(" %-22s", cell);
                std::fflush(stdout);
            }
            std::printf("\n%s%s", errors.c_str(), reasons.c_str());
            if (options.flaws) {
                for (const auto& [name, original] : originals) {
                    tryFlaws(scoring, name, key, story, profile, stage, rubric, original,
                             flaw_tallies);
                }
            }
            if (totals.size() == 2) {
                pairs[stage].first.push_back(totals.at("decision"));
                pairs[stage].second.push_back(totals.at("flash"));
            }
        }
    }

    std::printf("\nStyle notes, over %d drafts\n", drafts);
    std::printf("  sentences over %d words  %d of %d\n", recipe.max_sentence_words,
                sum.long_sentences, sum.sentences);
    std::printf("  chapters off length      %d of %d (%s words)\n", sum.chapters_off_length,
                sum.chapters, recipe.word_count_range.c_str());
    std::printf("  chapters with little talk %d of %d\n", sum.chapters_quiet, sum.chapters);
    std::printf("  choices over %d words     %d\n", recipe.max_choice_words, sum.long_choices);
    printSummary(tallies);
    printFlaws(flaw_tallies);
    if (options.flaws && options.dry_run) {
        std::printf("\n--flaws would add %d calls per judge\n", copies);
    }

    for (const auto& [stage, totals] : pairs) {
        double gap = 0;
        for (std::size_t i = 0; i < totals.first.size(); ++i) {
            gap += std::abs(totals.first[i] - totals.second[i]);
        }
        const double r = correlation(totals.first, totals.second);
        std::printf("\nStage %d agreement (%zu drafts): average gap %.1f points", stage,
                    totals.first.size(), gap / totals.first.size());
        if (totals.first.size() > 2 && std::isfinite(r)) std::printf(", correlation %.2f", r);
        std::printf("\n");
    }
    return 0;
}

}  // namespace

int main(int argc, char* argv[]) {
    Options options;
    try {
        options = parse(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n\n" << kUsage;
        return 2;
    }
    try {
        return run(options);
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
