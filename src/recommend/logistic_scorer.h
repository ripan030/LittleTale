#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "recommend/count_scorer.h"

namespace littletales::recommender {

// Logistic regression: one weight for each
// tag, learnt from the examples. An idea scores the sigmoid of the bias plus the
// weights of its three tags. A tag no example has weighs nothing.
class LogisticScorer : public IScorer {
public:
    // Trains at once; nothing is saved
    explicit LogisticScorer(const std::vector<Example>& examples);

    double bias() const { return bias_; }
    double weight(Slot slot, const std::string& value) const;
    double score(const Idea& idea) const override;

private:
    // The column of each tag seen: which part of an idea, and its value
    std::map<std::pair<int, std::string>, std::size_t> columns_;
    std::vector<double> weights_;
    double bias_ = 0;
};

}  // namespace littletales::recommender
