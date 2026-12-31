#include "recommend/label.h"

namespace littletales::recommender {

std::optional<Label> labelOf(const std::string& rating, bool favourite, int finishes) {
    if (rating == "loved") return Label{1.0, 1.0};
    if (rating == "ok") return Label{0.5, 1.0};
    if (rating == "no") return Label{0.0, 1.0};
    // Starred, or heard again: a hint, so it counts for half
    if (favourite || finishes >= 2) return Label{1.0, 0.5};
    return std::nullopt;
}

}  // namespace littletales::recommender
