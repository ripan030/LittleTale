#pragma once

#include <cstdint>
#include <mutex>
#include <string>

#include "repository/database.h"
#include "repository/story_repository.h"

namespace littletales {

// Keeps profiles and stories in an SQLite file.
class SqliteStoryRepository final : public IStoryRepository {
public:
    // Opens or creates the database at `path` (":memory:" is never saved).
    // Throws std::runtime_error if it cannot be used: it is left as it was.
    explicit SqliteStoryRepository(const std::string& path);

    Result<int64_t, RepoError> saveChildProfile(const ChildProfile& profile) override;
    Result<std::optional<ChildProfile>, RepoError> getChildProfile(int64_t child_id) const override;
    Result<std::optional<ChildProfile>, RepoError> getDefaultChildProfile() const override;
    Result<std::vector<ChildProfile>, RepoError> listChildProfiles() const override;
    Result<int64_t, RepoError> deleteChildProfile(int64_t child_id) override;
    Result<int64_t, RepoError> deleteAllData() override;

    Result<int64_t, RepoError> saveTheme(const CustomTheme& theme) override;
    Result<std::vector<CustomTheme>, RepoError> listThemes() const override;
    Result<int64_t, RepoError> deleteTheme(int64_t theme_id) override;

    Result<int64_t, RepoError> createDraftStory(
        int64_t child_id,
        const std::string& theme,
        const std::string& generation_model,
        const std::string& prompt_version,
        const DraftOrigin& origin = {}) override;
    Result<int64_t, RepoError> commitStage1(
        int64_t story_id, const Stage1Payload& payload, const std::string& model) override;
    Result<int64_t, RepoError> commitChoiceSelection(
        int64_t story_id, const std::string& selected_choice_id) override;
    Result<int64_t, RepoError> commitStage2(
        int64_t story_id, const Stage2Payload& payload, const std::string& model) override;
    Result<int64_t, RepoError> recordFailure(int64_t story_id, const std::string& error) override;
    Result<int64_t, RepoError> recordBlocked(int64_t story_id, const std::string& error) override;
    Result<int64_t, RepoError> retryStory(int64_t story_id) override;

    Result<int64_t, RepoError> recordUsage(const UsageRecord& record) override;
    Result<std::vector<UsageSum>, RepoError> getStoryUsage(int64_t story_id) const override;
    Result<std::vector<UsageSum>, RepoError> getTotalUsage() const override;

    Result<std::optional<StoryFeatures>, RepoError> getFeatures(int64_t story_id) const override;
    Result<std::vector<StoryFeatures>, RepoError> listFeatures(int64_t child_id) const override;
    Result<int64_t, RepoError> setRating(int64_t story_id, const std::string& rating) override;
    Result<int64_t, RepoError> addFinish(int64_t story_id) override;
    Result<int64_t, RepoError> forgetStory(int64_t story_id) override;

    Result<int64_t, RepoError> setFavourite(int64_t story_id, bool favourite) override;
    Result<int64_t, RepoError> setLastPage(int64_t story_id, int page) override;
    Result<int64_t, RepoError> deleteStory(int64_t story_id) override;
    Result<std::optional<Story>, RepoError> getStoryById(int64_t story_id) const override;
    Result<std::vector<StorySummary>, RepoError> getCompletedStoriesByChild(
        int64_t child_id) const override;
    Result<std::vector<StorySummary>, RepoError> getRecoverableStories(
        int64_t child_id) const override;

private:
    // Runs `work` alone and in one transaction, turning exceptions into errors
    template <typename T, typename Work>
    Result<T, RepoError> inTransaction(Transaction::Kind kind, Work work) const;

    // The same for deleting: afterwards nothing of it is left in the files
    template <typename Work>
    Result<int64_t, RepoError> deleteInTransaction(Work work);

    Result<int64_t, RepoError> endGeneration(
        int64_t story_id, StoryStatus status, const std::string& error);

    mutable std::mutex mutex_;
    mutable Database db_;
};

}  // namespace littletales
