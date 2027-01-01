#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace littletales::narration {

using StoryId = std::int64_t;
using ChildId = std::int64_t;

// How one job is spoken. Fixed when it is asked for.
struct VoiceSettings {
    int speakerId = 0;
    float speed = 1.0f;
    float silenceScale = 0.2f;
    double paragraphPause = 0.4;  // Seconds
    int threads = 2;
};

struct ChapterText {
    std::string title;
    std::vector<std::string> paragraphs;
};

// A story as handed over when its audio is asked for
struct StoryText {
    StoryId storyId = 0;
    ChildId childId = 0;
    bool finished = false;
    std::vector<ChapterText> chapters;
};

// When one sentence of a chapter's paragraphs is heard, in milliseconds from the
// start of the chapter's audio
struct SentenceTime {
    int paragraph = 0;  // From 0; the title has no time
    int sentence = 0;   // From 0 within its paragraph, as sentences() splits it
    std::int64_t start = 0;
    std::int64_t end = 0;

    bool operator==(const SentenceTime&) const = default;
};

enum class JobState { Queued, Making, Ready, Failed };

// What is kept for one story, besides its text and audio
struct Record {
    StoryId storyId = 0;
    ChildId childId = 0;
    std::string tone;
    VoiceSettings voice;
    JobState state = JobState::Queued;
    std::string job;  // Names the folder with the audio
    int chapters = 0;
    std::uint64_t order = 0;  // The oldest has the lowest
    std::string error;
};

}  // namespace littletales::narration
