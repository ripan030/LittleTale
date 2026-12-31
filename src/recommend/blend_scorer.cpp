#include "recommend/blend_scorer.h"

namespace littletales::recommender {

namespace {
// With this much weight of examples, the two count the same
constexpr double kHalfShare = 20;
}  // namespace

BlendScorer::BlendScorer(const std::vector<Example>& examples)
    : counting_(examples), model_(examples) {
    double total = 0;
    for (const auto& example : examples) total += example.weight;
    share_ = total / (total + kHalfShare);
}

double BlendScorer::score(const Idea& idea) const {
    return (1 - share_) * counting_.score(idea) + share_ * model_.score(idea);
}

}  // namespace littletales::recommender
