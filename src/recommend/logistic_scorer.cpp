#include "recommend/logistic_scorer.h"

#include <cmath>

namespace littletales::recommender {

namespace {

constexpr double kRate = 0.1;    // The size of each nudge
constexpr double kShrink = 0.1;  // Pulls weights to 0, against over-sureness
constexpr int kPasses = 1000;
constexpr Slot kSlots[] = {&Idea::theme, &Idea::problem, &Idea::friend_kind};

double sigmoid(double z) { return 1 / (1 + std::exp(-z)); }

}  // namespace

LogisticScorer::LogisticScorer(const std::vector<Example>& examples) {
    // The columns that are 1 in each example
    std::vector<std::vector<std::size_t>> rows;
    for (const auto& example : examples) {
        rows.emplace_back();
        for (int slot = 0; slot < 3; ++slot) {
            const std::string& value = example.idea.*kSlots[slot];
            if (value.empty()) continue;
            const auto found = columns_.emplace(std::make_pair(slot, value), columns_.size());
            rows.back().push_back(found.first->second);
        }
    }
    weights_.assign(columns_.size(), 0);

    for (int pass = 0; pass < kPasses; ++pass) {
        for (std::size_t r = 0; r < rows.size(); ++r) {
            double z = bias_;
            for (const std::size_t column : rows[r]) z += weights_[column];
            const double nudge =
                kRate * examples[r].weight * (sigmoid(z) - examples[r].liked);
            for (double& weight : weights_) weight -= kRate * kShrink * weight / rows.size();
            for (const std::size_t column : rows[r]) weights_[column] -= nudge;
            bias_ -= nudge;
        }
    }
}

double LogisticScorer::weight(Slot slot, const std::string& value) const {
    for (int i = 0; i < 3; ++i) {
        if (kSlots[i] != slot) continue;
        const auto found = columns_.find({i, value});
        if (found != columns_.end()) return weights_[found->second];
    }
    return 0;
}

double LogisticScorer::score(const Idea& idea) const {
    double z = bias_;
    for (const Slot slot : kSlots) z += weight(slot, idea.*slot);
    return sigmoid(z);
}

}  // namespace littletales::recommender
