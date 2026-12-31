#pragma once

#include <chrono>
#include <cstddef>
#include <ctime>
#include <string>
#include <unordered_set>
#include <vector>

#include "config/custom_theme.h"
#include "profile/profile_types.h"
#include "story/story_types.h"

// Rules that every IStoryRepository applies the same way.
namespace littletales::repository_rules {

inline bool isStorable(const ChildProfile& profile) {
    return !profile.name.empty() && profile.age > 0 && !profile.language.empty();
}

inline bool isStorable(const CustomTheme& theme) {
    return !theme.name.empty() && !theme.setting.empty();
}

// One stage's worth of chapters, numbered within that stage, none repeated
inline bool hasStageChapters(const std::vector<Chapter>& chapters, int stage) {
    if (chapters.size() != static_cast<std::size_t>(kChaptersPerStage)) {
        return false;
    }
    const int first = (stage - 1) * kChaptersPerStage + 1;
    std::unordered_set<int> seen;
    for (const auto& chapter : chapters) {
        if (chapter.chapter_number < first ||
            chapter.chapter_number >= first + kChaptersPerStage ||
            !seen.insert(chapter.chapter_number).second) {
            return false;
        }
    }
    return true;
}

inline bool isStorable(const Stage1Payload& payload) {
    return !payload.title.empty() &&
           payload.interaction.choices.size() == static_cast<std::size_t>(kChoicesPerStory) &&
           hasStageChapters(payload.chapters, 1);
}

inline bool isStorable(const Stage2Payload& payload) {
    return hasStageChapters(payload.chapters, 2);
}

// Such as "2026-12-29T10:00:00Z", so that text order is time order
inline std::string currentUtcTimestamp() {
    const std::time_t now =
        std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm utc{};
#if defined(_WIN32)
    gmtime_s(&utc, &now);
#else
    gmtime_r(&now, &utc);
#endif
    char text[sizeof "2026-12-29T10:00:00Z"] = {};
    std::strftime(text, sizeof text, "%Y-%m-%dT%H:%M:%SZ", &utc);
    return text;
}

}  // namespace littletales::repository_rules
