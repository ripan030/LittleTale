#include "recommend/count_scorer.h"

#include <utility>

namespace littletales::recommender {

CountScorer::CountScorer(std::vector<Example> examples) : examples_(std::move(examples)) {}

TagScore CountScorer::tag(Slot slot, const std::string& value) const {
    TagScore found;
    // An empty tag is not known, so it matches nothing
    for (const auto& example : examples_) {
        if (value.empty() || example.idea.*slot != value) continue;
        found.liked += example.weight * example.liked;
        found.weight += example.weight;
    }
    found.score = (found.liked + 1) / (found.weight + 2);
    return found;
}

double CountScorer::score(const Idea& idea) const {
    return (tag(&Idea::theme, idea.theme).score + tag(&Idea::problem, idea.problem).score +
            tag(&Idea::friend_kind, idea.friend_kind).score) / 3;
}

}  // namespace littletales::recommender
