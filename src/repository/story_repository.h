#pragma once

#include <cstdint>
#include <string>
#include <optional>
#include <vector>
#include "config/custom_theme.h"
#include "llm/model_usage.h"
#include "profile/profile_types.h"
#include "story/story_types.h"
#include "common/result.h"

namespace littletales {

enum class RepoError {
    None,
    NotFound,
    ConstraintViolation,  // Duplicate choice, duplicate chapter, missing FK, duplicate interaction
    InvalidState,         // Precondition status mismatch at storage boundary
    InternalError
};

struct StorySummary {
    int64_t id = 0;
    int64_t child_id = 0;
    std::string title;
    std::string theme;
    StoryStatus status = StoryStatus::DRAFT;
    std::string created_at;
    std::string updated_at;
    bool favourite = false;
    int last_page = 0;         // Chapter index last read; 0 is the first
    std::string last_read_at;  // Empty if never read
    std::string summary;       // Empty until the first half is written
    std::string rating;        // "loved", "ok", "no" or empty
};

// What the recommender knows of one story. It holds no story text and outlives
// a deleted story. Empty strings are not known.
struct StoryFeatures {
    int64_t story_id = 0;
    int64_t child_id = 0;
    std::string theme;
    std::string problem_kind;       // Tags of the story as written
    std::string friend_kind;
    std::string suggested_problem;  // What was asked for, if anything was
    std::string suggested_friend;
    std::string rating;             // "loved", "ok", "no" or empty
    int finishes = 0;
    bool favourite = false;
    std::string source = "parent";  // Or "suggestion"
    bool explored = false;          // Suggested at random
    std::string created_at;
};

// Who asked for a story, and for what: kept with its features
struct DraftOrigin {
    std::string source = "parent";  // Or "suggestion"
    std::string suggested_problem;  // Empty if the writer chooses
    std::string suggested_friend;
    bool explored = false;          // Suggested at random
};

enum class UsageRole { Writer, Judge };

// The tokens of one reply, and what they were spent on
struct UsageRecord {
    int64_t story_id = 0;
    int stage = 1;
    int draft = 1;
    UsageRole role = UsageRole::Writer;
    ModelUsage tokens;
};

// Tokens added up over every reply of one model in one role
struct UsageSum {
    int stage = 0;  // 0 when added up over both
    UsageRole role = UsageRole::Writer;
    ModelUsage tokens;
};

// The only storage interface. The app depends on nothing else about storage, and
// every implementation must pass tests/repository_test.cpp.
class IStoryRepository {
public:
    virtual ~IStoryRepository() = default;

    // --- Profile Persistence ---
    // Inserts when profile.id is 0, otherwise updates that profile (NotFound if
    // there is none). Returns the profile's ID. Validate with validateProfile first.
    virtual Result<int64_t, RepoError> saveChildProfile(const ChildProfile& profile) = 0;
    virtual Result<std::optional<ChildProfile>, RepoError> getChildProfile(int64_t child_id) const = 0;
    virtual Result<std::optional<ChildProfile>, RepoError> getDefaultChildProfile() const = 0;
    // Oldest first
    virtual Result<std::vector<ChildProfile>, RepoError> listChildProfiles() const = 0;
    // Removes the profile and all of that child's stories, for good
    virtual Result<int64_t, RepoError> deleteChildProfile(int64_t child_id) = 0;
    // Removes every profile, story and theme
    virtual Result<int64_t, RepoError> deleteAllData() = 0;

    // --- A parent's own themes ---
    // Inserts when theme.id is 0, otherwise updates it (NotFound if there is
    // none, or it was deleted). Returns the ID. Validate with validateTheme first.
    virtual Result<int64_t, RepoError> saveTheme(const CustomTheme& theme) = 0;
    // Oldest first, deleted ones included
    virtual Result<std::vector<CustomTheme>, RepoError> listThemes() const = 0;
    // Stops it being offered. It is removed once no story uses it.
    virtual Result<int64_t, RepoError> deleteTheme(int64_t theme_id) = 0;

    // --- Story Lifecycle & Atomic Stage Transitions ---
    virtual Result<int64_t, RepoError> createDraftStory(
        int64_t child_id,
        const std::string& theme,
        const std::string& generation_model,
        const std::string& prompt_version,
        const DraftOrigin& origin = {}) = 0;

    // Atomic: saves title, characters, summary, story_state, Chapters 1-2, Interaction, -> WAITING_FOR_CHOICE
    virtual Result<int64_t, RepoError> commitStage1(
        int64_t story_id,
        const Stage1Payload& payload,
        const std::string& model) = 0;  // The model that answered

    // Atomic: sets selected_choice_id (only if unset), -> STAGE2_GENERATING
    virtual Result<int64_t, RepoError> commitChoiceSelection(
        int64_t story_id,
        const std::string& selected_choice_id) = 0;

    // Atomic: saves Chapters 3-4, updates summary & story_state, -> COMPLETED.
    // Moves the reading place to Chapter 3, where the reader goes on.
    virtual Result<int64_t, RepoError> commitStage2(
        int64_t story_id,
        const Stage2Payload& payload,
        const std::string& model) = 0;

    // Marks an unfinished generation FAILED, saving the error and counting it
    virtual Result<int64_t, RepoError> recordFailure(
        int64_t story_id,
        const std::string& error) = 0;

    // Like recordFailure, but -> BLOCKED: not recoverable and never retried
    virtual Result<int64_t, RepoError> recordBlocked(
        int64_t story_id,
        const std::string& error) = 0;

    // FAILED -> STAGE2_GENERATING if a choice was saved, else DRAFT
    virtual Result<int64_t, RepoError> retryStory(int64_t story_id) = 0;

    // --- Token usage ---
    // Usage is a record of what was spent: no kind of delete removes it, and the
    // story it names need not exist.
    virtual Result<int64_t, RepoError> recordUsage(const UsageRecord& record) = 0;
    // By stage, the writer before the judge, then by model
    virtual Result<std::vector<UsageSum>, RepoError> getStoryUsage(int64_t story_id) const = 0;
    // The same over every story, not split by stage
    virtual Result<std::vector<UsageSum>, RepoError> getTotalUsage() const = 0;

    // --- What the recommender learns from ---
    // A story's features are made with its draft, tagged by commitStage1, kept
    // when the story is deleted, and removed with their child.
    virtual Result<std::optional<StoryFeatures>, RepoError> getFeatures(int64_t story_id) const = 0;
    // Oldest story first
    virtual Result<std::vector<StoryFeatures>, RepoError> listFeatures(int64_t child_id) const = 0;
    // The latest rating replaces any before it: "loved", "ok" or "no"
    virtual Result<int64_t, RepoError> setRating(int64_t story_id, const std::string& rating) = 0;
    // Counts one more reading to the end
    virtual Result<int64_t, RepoError> addFinish(int64_t story_id) = 0;
    // Removes them, for a story that was never seen. Fine if there are none.
    virtual Result<int64_t, RepoError> forgetStory(int64_t story_id) = 0;

    // --- Queries & Library ---
    // Marking a favourite does not change updated_at
    virtual Result<int64_t, RepoError> setFavourite(int64_t story_id, bool favourite) = 0;
    // Saves where reading stopped, and when. Does not change updated_at. A page
    // outside the story is a ConstraintViolation.
    virtual Result<int64_t, RepoError> setLastPage(int64_t story_id, int page) = 0;
    // Removes the story with its chapters and question, for good
    virtual Result<int64_t, RepoError> deleteStory(int64_t story_id) = 0;
    virtual Result<std::optional<Story>, RepoError> getStoryById(int64_t story_id) const = 0;
    virtual Result<std::vector<StorySummary>, RepoError> getCompletedStoriesByChild(int64_t child_id) const = 0;
    virtual Result<std::vector<StorySummary>, RepoError> getRecoverableStories(int64_t child_id) const = 0;
};

}  // namespace littletales
