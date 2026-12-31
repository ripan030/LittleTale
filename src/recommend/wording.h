#pragma once

#include <string>

#include "recommend/idea.h"

namespace littletales::recommender {

// Such as "Magical Garden: a shy frog"
std::string cardText(const Idea& idea, const std::string& theme_name);

// The section of the introduction prompt that asks for the idea. Empty without
// a known problem and friend, which leaves the choice to the writer.
std::string ideaSection(const std::string& problem, const std::string& friend_kind);

}  // namespace littletales::recommender
