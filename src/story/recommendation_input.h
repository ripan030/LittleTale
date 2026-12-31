#pragma once

#include <vector>

#include "recommend/idea.h"
#include "recommend/label.h"
#include "repository/story_repository.h"

// Stored stories, as the recommender takes them. `stories` oldest first.
namespace littletales {

// What the child has heard lately: the story as written, or what was asked for
// where it never was
inline std::vector<recommender::Idea> historyOf(const std::vector<StoryFeatures>& stories) {
    std::vector<recommender::Idea> history;
    for (const auto& story : stories) {
        history.push_back(
            {story.theme,
             story.problem_kind.empty() ? story.suggested_problem : story.problem_kind,
             story.friend_kind.empty() ? story.suggested_friend : story.friend_kind});
    }
    return history;
}

// The stories whose liking is known, by what was in fact written
inline std::vector<recommender::Example> examplesOf(const std::vector<StoryFeatures>& stories) {
    std::vector<recommender::Example> examples;
    for (const auto& story : stories) {
        const auto label = recommender::labelOf(story.rating, story.favourite, story.finishes);
        if (!label) continue;
        examples.push_back({{story.theme, story.problem_kind, story.friend_kind},
                            label->liked, label->weight});
    }
    return examples;
}

}  // namespace littletales
