#pragma once

#include <string>
#include <vector>

namespace littletales::narration {

// Runs of spaces and line breaks become one space, and those at the ends go.
// What is shown and what is spoken both start from this, so that they agree.
std::string tidied(const std::string& text);

// The sentences of a paragraph, tidied. Joined with single spaces they give
// tidied(paragraph) back.
std::vector<std::string> sentences(const std::string& paragraph);

}  // namespace littletales::narration
