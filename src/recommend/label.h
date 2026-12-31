#pragma once

#include <optional>
#include <string>

// Part of the recommender, which uses nothing of the rest of the app
namespace littletales::recommender {

// Whether a story was liked, from 0 to 1, and how much to trust that
struct Label {
    double liked = 0;
    double weight = 0;
};

// `rating` is "loved", "ok", "no" or empty. A rating is believed over anything
// else. Empty when nothing is known, which is not the same as disliked.
std::optional<Label> labelOf(const std::string& rating, bool favourite, int finishes);

}  // namespace littletales::recommender
