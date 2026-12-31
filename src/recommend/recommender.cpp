#include "recommend/recommender.h"

#include <algorithm>
#include <set>
#include <utility>

#include "recommend/blend_scorer.h"
#include "recommend/count_scorer.h"
#include "recommend/logistic_scorer.h"

namespace littletales::recommender {

namespace {

std::size_t below(std::size_t size, std::mt19937& random) {
    return std::uniform_int_distribution<std::size_t>(0, size - 1)(random);
}

bool same(const Idea& a, const Idea& b) {
    return a.theme == b.theme && a.problem == b.problem && a.friend_kind == b.friend_kind;
}

}  // namespace

std::unique_ptr<IScorer> makeScorer(ScorerKind kind, const std::vector<Example>& labelled) {
    switch (kind) {
        case ScorerKind::Logistic: return std::make_unique<LogisticScorer>(labelled);
        case ScorerKind::Blend: return std::make_unique<BlendScorer>(labelled);
        case ScorerKind::Counting: break;
    }
    return std::make_unique<CountScorer>(labelled);
}

Recommender::Recommender(Config config) : config_(std::move(config)) {}

std::vector<Idea> Recommender::candidates(const std::vector<std::string>& themes) const {
    std::vector<Idea> made;
    for (const auto& theme : themes) {
        const auto listed = config_.theme_friends.find(theme);
        const auto& suited =
            listed != config_.theme_friends.end() ? listed->second : config_.friend_kinds;
        for (const auto& problem : config_.problem_kinds) {
            for (const auto& friend_kind : suited) made.push_back({theme, problem, friend_kind});
        }
    }
    return made;
}

std::vector<Idea> Recommender::allowed(const std::vector<std::string>& themes,
                                       const std::vector<Idea>& history,
                                       const std::vector<Idea>& turned_down) const {
    std::set<std::string> problems, friends;
    const std::size_t recent =
        std::min(history.size(), static_cast<std::size_t>(config_.recent_stories));
    for (std::size_t i = history.size() - recent; i < history.size(); ++i) {
        problems.insert(history[i].problem);
        friends.insert(history[i].friend_kind);
    }

    std::vector<Idea> open, fresh;
    for (auto& idea : candidates(themes)) {
        const auto matches = [&idea](const Idea& other) { return same(idea, other); };
        if (std::any_of(turned_down.begin(), turned_down.end(), matches)) continue;
        if (!problems.count(idea.problem) && !friends.count(idea.friend_kind)) {
            fresh.push_back(idea);
        }
        open.push_back(std::move(idea));
    }
    return fresh.empty() ? open : fresh;
}

std::optional<Pick> Recommender::pick(const IScorer& scorer,
                                      const std::vector<std::string>& themes,
                                      const std::vector<Idea>& history,
                                      const std::vector<Idea>& turned_down,
                                      std::mt19937& random) const {
    const std::vector<Idea> ideas = allowed(themes, history, turned_down);
    if (ideas.empty()) return std::nullopt;

    if (config_.explore_one_in > 0 &&
        below(static_cast<std::size_t>(config_.explore_one_in), random) == 0) {
        const Idea& idea = ideas[below(ideas.size(), random)];
        return Pick{idea, scorer.score(idea), true};
    }
    std::vector<double> scores;
    for (const auto& idea : ideas) scores.push_back(scorer.score(idea));
    const double best = *std::max_element(scores.begin(), scores.end());
    std::vector<std::size_t> top;
    for (std::size_t i = 0; i < ideas.size(); ++i) {
        if (scores[i] >= best - 1e-9) top.push_back(i);
    }
    const std::size_t chosen = top[below(top.size(), random)];
    return Pick{ideas[chosen], scores[chosen], false};
}

std::optional<Pick> Recommender::recommend(const std::vector<std::string>& themes,
                                           const std::vector<Example>& labelled,
                                           const std::vector<Idea>& history,
                                           const std::vector<Idea>& turned_down,
                                           std::mt19937& random) const {
    return pick(*makeScorer(config_.scorer, labelled), themes, history, turned_down, random);
}

}  // namespace littletales::recommender
