#pragma once

#include <vector>

#include "recommend/count_scorer.h"
#include "recommend/logistic_scorer.h"

namespace littletales::recommender {

// Counting while little is known, the model more as ratings come in:
// (1 - share) x counting + share x model, where share = n / (n + 20) and n is
// the sum of the examples' weights.
class BlendScorer : public IScorer {
public:
    explicit BlendScorer(const std::vector<Example>& examples);

    double share() const { return share_; }  // The model's, from 0 towards 1
    double score(const Idea& idea) const override;

private:
    CountScorer counting_;
    LogisticScorer model_;
    double share_ = 0;
};

}  // namespace littletales::recommender
