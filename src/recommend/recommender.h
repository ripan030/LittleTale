#pragma once

#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "recommend/config.h"
#include "recommend/scorer.h"

namespace littletales::recommender {

struct Pick {
    Idea idea;
    double score = 0;
    bool explored = false;  // Taken at random, not for its score
};

// The scorer of that kind, built from the examples
std::unique_ptr<IScorer> makeScorer(ScorerKind kind, const std::vector<Example>& labelled);

// What to write about next. It works from what it is given alone: no database,
// screen, clock or model.
class Recommender {
public:
    explicit Recommender(Config config);

    const Config& config() const { return config_; }

    // Every theme with every problem kind and every friend that suits it
    std::vector<Idea> candidates(const std::vector<std::string>& themes) const;

    // The candidates that may be offered now: none that was turned down, and
    // none with a problem or friend of the last stories in `history` (oldest
    // first). That second rule is dropped if it would leave nothing.
    std::vector<Idea> allowed(const std::vector<std::string>& themes,
                              const std::vector<Idea>& history,
                              const std::vector<Idea>& turned_down = {}) const;

    // The best of the allowed ideas, ties broken at random; one time in
    // `explore_one_in` any of them. Empty if none is allowed.
    std::optional<Pick> pick(const IScorer& scorer, const std::vector<std::string>& themes,
                             const std::vector<Idea>& history,
                             const std::vector<Idea>& turned_down, std::mt19937& random) const;

    // pick() with the scorer the settings name, built from `labelled`
    std::optional<Pick> recommend(const std::vector<std::string>& themes,
                                  const std::vector<Example>& labelled,
                                  const std::vector<Idea>& history,
                                  const std::vector<Idea>& turned_down,
                                  std::mt19937& random) const;

private:
    Config config_;
};

}  // namespace littletales::recommender
