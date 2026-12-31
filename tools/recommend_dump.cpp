// Prints what the recommender knows of one child, and what it would offer next:
// the matrix of stories, what counting and the model make of every tag, and the
// next idea.
//
//   recommend_dump <library.db> <profile name> [seed]
//
// It reads a temporary copy. Opening a library brings it up to the present
// format, which must not happen to the real one just to look at it.

#include <sqlite3.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "config/story_config.h"
#include "recommend/blend_scorer.h"
#include "recommend/count_scorer.h"
#include "recommend/logistic_scorer.h"
#include "recommend/recommender.h"
#include "recommend/wording.h"
#include "repository/sqlite_story_repo.h"
#include "story/recommendation_input.h"
#include "theme/theme_catalog.h"

using namespace littletales;
using recommender::Idea;

namespace {

class Copy {
public:
    explicit Copy(const std::string& source) {
        std::string name =
            (std::filesystem::temp_directory_path() / "littletales-XXXXXX").string();
        if (!mkdtemp(name.data())) throw std::runtime_error("No temporary directory");
        dir_ = name;
        sqlite3 *from = nullptr, *to = nullptr;
        bool copied = false;
        if (sqlite3_open_v2(source.c_str(), &from, SQLITE_OPEN_READONLY, nullptr) == SQLITE_OK &&
            sqlite3_open(path().c_str(), &to) == SQLITE_OK) {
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
            throw std::runtime_error("Cannot read the library " + source);
        }
    }
    ~Copy() {
        std::error_code ignored;
        std::filesystem::remove_all(dir_, ignored);
    }
    Copy(const Copy&) = delete;
    Copy& operator=(const Copy&) = delete;

    std::string path() const { return dir_ + "/library.db"; }

private:
    std::string dir_;
};

std::string orDash(const std::string& text) { return text.empty() ? "-" : text; }

std::string fixed(double value) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(2) << value;
    return out.str();
}

// Columns padded to their widest cell
void table(const std::vector<std::vector<std::string>>& rows) {
    std::vector<std::size_t> widths;
    for (const auto& row : rows) {
        widths.resize(std::max(widths.size(), row.size()));
        for (std::size_t i = 0; i < row.size(); ++i) {
            widths[i] = std::max(widths[i], row[i].size());
        }
    }
    for (const auto& row : rows) {
        std::cout << " ";
        for (std::size_t i = 0; i < row.size(); ++i) {
            std::cout << " " << row[i];
            if (i + 1 < row.size()) std::cout << std::string(widths[i] - row[i].size() + 1, ' ');
        }
        std::cout << "\n";
    }
}

void printMatrix(const IStoryRepository& repo, const std::vector<StoryFeatures>& stories) {
    std::cout << "\n== Matrix: one row per story, oldest first ==\n";
    std::vector<std::vector<std::string>> rows = {
        {"id", "theme", "problem", "friend", "asked problem", "asked friend", "source",
         "explored", "rating", "finishes", "favourite", "liked", "weight", "title"}};
    for (const auto& story : stories) {
        const auto label = recommender::labelOf(story.rating, story.favourite, story.finishes);
        const auto saved = repo.getStoryById(story.story_id);
        const std::string title = saved.ok && saved.value ? saved.value->title : "(deleted)";
        rows.push_back({std::to_string(story.story_id), story.theme, orDash(story.problem_kind),
                        orDash(story.friend_kind), orDash(story.suggested_problem),
                        orDash(story.suggested_friend), story.source,
                        story.explored ? "yes" : "no", orDash(story.rating),
                        std::to_string(story.finishes), story.favourite ? "yes" : "no",
                        label ? fixed(label->liked) : "-", label ? fixed(label->weight) : "-",
                        orDash(title)});
    }
    table(rows);
}

void printScores(const recommender::CountScorer& scorer,
                 const recommender::LogisticScorer& model, const std::string& name,
                 recommender::Slot slot, const std::vector<std::string>& values) {
    std::cout << "\n" << name << "\n";
    std::vector<std::vector<std::string>> rows = {{"tag", "score", "liked", "weight", "model weight"}};
    for (const auto& value : values) {
        const auto found = scorer.tag(slot, value);
        rows.push_back({value, fixed(found.score), fixed(found.liked), fixed(found.weight),
                        fixed(model.weight(slot, value))});
    }
    table(rows);
}

const char* named(recommender::ScorerKind kind) {
    switch (kind) {
        case recommender::ScorerKind::Logistic: return "logistic";
        case recommender::ScorerKind::Blend: return "blend";
        case recommender::ScorerKind::Counting: break;
    }
    return "counting";
}

std::string words(const Idea& idea) {
    return idea.theme + " / " + idea.problem + " / " + idea.friend_kind;
}

void run(const std::string& library, const std::string& name, unsigned seed) {
    const std::string root = PROJECT_ROOT_DIR;
    StoryConfig config(root + "/config");
    if (const auto loaded = config.load(); !loaded.ok) throw std::runtime_error(loaded.message);
    const auto settings = recommender::loadConfig(root + "/config/recommender.json");
    if (!settings.ok) throw std::runtime_error(settings.message);

    const Copy copy(library);
    SqliteStoryRepository repo(copy.path());

    const auto profiles = repo.listChildProfiles();
    if (!profiles.ok) throw std::runtime_error(profiles.message);
    const ChildProfile* child = nullptr;
    std::string names;
    for (const auto& profile : profiles.value) {
        if (!child && profile.name == name) child = &profile;
        names += (names.empty() ? "" : ", ") + profile.name;
    }
    if (!child) {
        throw std::runtime_error("No profile named \"" + name + "\". There are: " +
                                 (names.empty() ? "none" : names));
    }

    // The themes on offer, as Home lists them
    std::vector<std::string> themes;
    for (const auto& theme : config.getAllThemes()) themes.push_back(theme.id);
    const auto own = repo.listThemes();
    if (!own.ok) throw std::runtime_error(own.message);
    for (const auto& theme : own.value) {
        if (!theme.deleted) themes.push_back(customThemeId(theme.id));
    }

    const auto stories = repo.listFeatures(child->id);
    if (!stories.ok) throw std::runtime_error(stories.message);
    const auto examples = examplesOf(stories.value);
    const auto history = historyOf(stories.value);
    std::cout << child->name << " (profile " << child->id << "): " << stories.value.size()
              << " stories, " << examples.size() << " with a label\n";
    printMatrix(repo, stories.value);

    const recommender::CountScorer counting(examples);
    const recommender::LogisticScorer model(examples);
    const recommender::BlendScorer blend(examples);
    const auto scorer = recommender::makeScorer(settings.value.scorer, examples);
    const recommender::Recommender chooser(settings.value);
    std::cout << "\n== Per tag ==\n"
              << "  score: counting, (liked + 1) / (weight + 2); 0.50 is no information\n"
              << "  model weight: logistic regression; 0.00 is no information\n"
              << "  Model bias " << fixed(model.bias()) << "; its share of the blend "
              << fixed(blend.share()) << "\n";
    printScores(counting, model, "theme", &Idea::theme, themes);
    printScores(counting, model, "problem", &Idea::problem, settings.value.problem_kinds);
    printScores(counting, model, "friend", &Idea::friend_kind, settings.value.friend_kinds);

    std::cout << "\n== Next recommended combo ==\n";
    const std::size_t recent = std::min(
        history.size(), static_cast<std::size_t>(settings.value.recent_stories));
    std::set<std::string> problems, friends;
    for (std::size_t i = history.size() - recent; i < history.size(); ++i) {
        if (!history[i].problem.empty()) problems.insert(history[i].problem);
        if (!history[i].friend_kind.empty()) friends.insert(history[i].friend_kind);
    }
    const auto list = [](const std::set<std::string>& values) {
        std::string joined;
        for (const auto& value : values) joined += (joined.empty() ? "" : ", ") + value;
        return joined.empty() ? std::string("none") : joined;
    };
    std::cout << "  Held back, as heard in the last " << recent << " stories: problems "
              << list(problems) << "; friends " << list(friends) << "\n";

    std::vector<Idea> allowed = chooser.allowed(themes, history);
    std::stable_sort(allowed.begin(), allowed.end(), [&](const Idea& a, const Idea& b) {
        return scorer->score(a) > scorer->score(b) + 1e-9;
    });
    std::cout << "  Scorer in use, from config/recommender.json: "
              << named(settings.value.scorer) << "\n"
              << "  Best of the " << allowed.size() << " ideas allowed, by that scorer:\n";
    std::vector<std::vector<std::string>> best = {
        {"theme / problem / friend", "counting", "model", "blend"}};
    for (std::size_t i = 0; i < allowed.size() && i < 5; ++i) {
        best.push_back({words(allowed[i]), fixed(counting.score(allowed[i])),
                        fixed(model.score(allowed[i])), fixed(blend.score(allowed[i]))});
    }
    table(best);

    // Each starts from the same seed, so that they differ by their scores alone
    std::cout << "\n== Next combo of each scorer (seed " << seed << ") ==\n";
    for (const auto kind : {recommender::ScorerKind::Counting, recommender::ScorerKind::Logistic,
                            recommender::ScorerKind::Blend}) {
        std::cout << "\n" << named(kind)
                  << (kind == settings.value.scorer ? " (in use by the app)" : "") << "\n";
        std::mt19937 random(seed);
        const auto pick = chooser.pick(*recommender::makeScorer(kind, examples), themes, history,
                                       {}, random);
        if (!pick) {
            std::cout << "  Nothing can be offered.\n";
            continue;
        }
        const auto theme = findTheme(config, own.value, pick->idea.theme, false);
        std::cout << "  Pick: " << words(pick->idea) << ", score " << fixed(pick->score) << ", "
                  << (pick->explored ? "taken at random (exploring)" : "for its score") << "\n"
                  << "  Card: "
                  << recommender::cardText(pick->idea,
                                           theme ? theme->display_name : pick->idea.theme)
                  << "\n";
    }
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc < 3 || argc > 4) {
        std::cerr << "Usage: recommend_dump <library.db> <profile name> [seed]\n";
        return 2;
    }
    try {
        unsigned seed = std::random_device{}();
        if (argc == 4) seed = static_cast<unsigned>(std::stoul(argv[3]));
        run(argv[1], argv[2], seed);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
