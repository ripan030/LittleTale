#pragma once

#include "recommend/idea.h"

namespace littletales::recommender {

// How much an idea is expected to be liked, from 0 to 1
class IScorer {
public:
    virtual ~IScorer() = default;
    virtual double score(const Idea& idea) const = 0;
};

}  // namespace littletales::recommender
