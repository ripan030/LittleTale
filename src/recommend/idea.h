#pragma once

#include <string>

// The recommender uses nothing of the rest of the app, so these are its own
namespace littletales::recommender {

// What a story is about. An empty string is not known.
struct Idea {
    std::string theme;
    std::string problem;
    std::string friend_kind;
};

// One past story whose liking is known, or guessed at
struct Example {
    Idea idea;
    double liked = 0;   // 0 to 1
    double weight = 0;  // How much to trust `liked`
};

}  // namespace littletales::recommender
