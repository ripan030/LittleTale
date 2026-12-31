#pragma once

#include <string>
#include <vector>

#include "recommend/scorer.h"

namespace littletales::recommender {

// One part of an idea, such as Idea::problem
using Slot = std::string Idea::*;

struct TagScore {
    double score = 0.5;
    double liked = 0;   // Sum of weight x liked
    double weight = 0;  // Sum of weight
};

// Counts likes. Each tag scores (liked + 1) / (weight + 2), so that one never
// tried scores 0.5, and an idea scores the mean of its three tags.
class CountScorer : public IScorer {
public:
    explicit CountScorer(std::vector<Example> examples);

    TagScore tag(Slot slot, const std::string& value) const;
    double score(const Idea& idea) const override;

private:
    std::vector<Example> examples_;
};

}  // namespace littletales::recommender
