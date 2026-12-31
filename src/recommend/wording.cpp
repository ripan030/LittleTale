#include "recommend/wording.h"

namespace littletales::recommender {

namespace {

// How each kind of problem reads after the friend's name, and before it
struct Wording {
    const char* kind;
    const char* before;  // "a shy frog"
    const char* after;   // "a frog who wants to reach something"
    const char* problem;  // For the writer
};

constexpr Wording kWordings[] = {
    {"reaching", "", " who wants to reach something", "it wants to reach something"},
    {"crossing", "", " who wants to get across", "it wants to get across something"},
    {"finding", "", " who wants to find something", "it wants to find something"},
    {"mending", "", " who wants to mend something", "it wants to mend something"},
    {"making", "", " who wants to make something", "it wants to make something"},
    {"sharing", "", " who wants to share something", "it wants to share something"},
    {"learning", "", " who wants to learn something", "it does not know how to do something"},
    {"shy", "shy ", "", "it feels shy"},
    {"bored", "bored ", "", "it feels bored"},
    {"left_out", "left-out ", "", "it feels left out"},
};

const Wording* wordingOf(const std::string& kind) {
    for (const auto& wording : kWordings) {
        if (kind == wording.kind) return &wording;
    }
    return nullptr;
}

}  // namespace

std::string cardText(const Idea& idea, const std::string& theme_name) {
    const Wording* wording = wordingOf(idea.problem);
    const std::string name = idea.friend_kind == "other" ? "friend" : idea.friend_kind;
    const std::string words = (wording ? wording->before : "") + name +
                              (wording ? wording->after : "");
    const bool vowel = std::string("aeiou").find(words.front()) != std::string::npos;
    return theme_name + (vowel ? ": an " : ": a ") + words;
}

std::string ideaSection(const std::string& problem, const std::string& friend_kind) {
    const Wording* wording = wordingOf(problem);
    if (!wording || friend_kind.empty()) return "";
    const std::string who = friend_kind == "other"
                                ? "a creature or thing that suits the setting"
                                : "a " + friend_kind;
    return "THE IDEA FOR THIS STORY:\n- The friend is " + who + ".\n- The friend's problem: " +
           wording->problem +
           ".\nUse this idea, even if an earlier story had the same kind of problem: then give "
           "it a new cause and a new thing wanted. Set problem_kind to \"" + problem +
           "\" and friend_kind to \"" + friend_kind + "\".\n\n";
}

}  // namespace littletales::recommender
