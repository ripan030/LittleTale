#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "config/story_config.h"
#include "llm/llm_provider.h"
#include "prompt/prompt_builder.h"
#include "recommend/idea.h"
#include "repository/story_repository.h"
#include "scoring/story_judge.h"
#include "validation/story_validator.h"

namespace littletales {

enum class StoryError {
    None,
    ProfileNotFound,
    ThemeNotFound,
    StoryNotFound,
    InvalidChoice,
    InvalidState,      // e.g. choosing twice
    GenerationFailed,  // Model or validation failure; can be resumed
    Blocked,           // Safety filter
    Offline,           // These four can be resumed, once the cause is gone
    TooSlow,
    RateLimited,
    KeyRejected,
    Cancelled,         // The caller gave up; the story is left as it was
    StorageError
};

struct StoryResult {
    StoryError error = StoryError::None;
    std::string message;
    int64_t story_id = 0;  // Set once a story exists, even on failure
    Story story;           // Filled on success
    bool ok() const { return error == StoryError::None; }
};

// What a story is asked for
struct StoryRequest {
    std::string theme_id;
    // A suggested idea; the writer chooses without one. Its theme is `theme_id`.
    std::optional<recommender::Idea> idea;
    bool explored = false;  // The idea was picked at random
};

// Runs the story flow. Every step works from the saved story, so an
// interrupted one can be resumed. Meant for one caller at a time.
class StoryManager {
public:
    // All dependencies must outlive the manager.
    StoryManager(IStoryRepository& repository,
                 ILLMProvider& llm,
                 const IStoryValidator& validator,
                 const PromptBuilder& prompts,
                 const StoryConfig& config,
                 // Without a judge, or with scoring off, drafts are not scored
                 scoring::IStoryJudge* judge = nullptr,
                 scoring::ScoringConfig scoring = {});

    // `control` can stop the writing, or limit how long it takes
    StoryResult startStory(int64_t child_id, const StoryRequest& request,
                           const RequestControl& control = {});
    // A parent's own choice of theme
    StoryResult startStory(int64_t child_id, const std::string& theme_id,
                           const RequestControl& control = {});
    StoryResult chooseBranch(int64_t story_id, const std::string& choice_id,
                             const RequestControl& control = {});
    StoryResult resumeStory(int64_t story_id, const RequestControl& control = {});

private:
    static constexpr size_t kEarlierStories = 6;  // Told to the writer, to avoid repeats
    static constexpr int kUnjudgedAttempts = 2;  // When only the format is checked

    // Summaries of the child's other stories with this theme, newest first,
    // finished or not. Empty if they cannot be read: a repeat beats no story.
    std::vector<std::string> earlierStories(const Story& story) const;
    StoryResult runStage1(const Story& story, const RequestControl& control);
    StoryResult runStage2(const Story& story, const RequestControl& control);
    // Writes a stage. With scoring on, drafts are judged and rewritten until
    // one passes or they run out, and the best that may be shown is returned.
    // Each draft is one call of the writer, whether or not the reply is usable.
    template <typename Payload, typename Validate>
    StoryError writeStage(const std::string& prompt, GenerationStage stage, const Story& saved,
                          const ChildProfile& profile, const RequestControl& control,
                          Validate validate, Payload& payload, std::string& model,
                          std::string& message);
    StoryResult fail(int64_t story_id, StoryError error, const std::string& message);
    StoryResult load(int64_t story_id) const;

    IStoryRepository& repository_;
    ILLMProvider& llm_;
    const IStoryValidator& validator_;
    const PromptBuilder& prompts_;
    const StoryConfig& config_;
    scoring::IStoryJudge* const judge_;
    const scoring::ScoringConfig scoring_;
};

}  // namespace littletales
