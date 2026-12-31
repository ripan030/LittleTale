#include <gtest/gtest.h>
#include "repository/sqlite_story_repo.h"

#include <memory>
#include <ostream>

using namespace littletales;
using S = StoryStatus;

// The contract every IStoryRepository must meet. To cover a new storage, add its
// factory to the INSTANTIATE_TEST_SUITE_P list at the end of this file.
struct RepositoryFactory {
    const char* name;
    std::unique_ptr<IStoryRepository> (*make)();
};

// Keeps test names stable
void PrintTo(const RepositoryFactory& factory, std::ostream* out) { *out << factory.name; }

class RepositoryTest : public ::testing::TestWithParam<RepositoryFactory> {
protected:
    std::unique_ptr<IStoryRepository> owned_ = GetParam().make();
    IStoryRepository& repo_ = *owned_;
    int64_t child_ = 0;
    Stage1Payload stage1_;
    Stage2Payload stage2_;

    void SetUp() override {
        ChildProfile profile;
        profile.name = "Aarav";
        profile.age = 6;
        profile.language = "English";
        child_ = repo_.saveChildProfile(profile).value;

        stage1_.title = "Title";
        stage1_.chapters = {{1, "one", {}}, {2, "two", {}}};
        stage1_.interaction.choices = {
            {"A", "a", {{"event a"}, "end a"}},
            {"B", "b", {{"event b"}, "end b"}}};
        stage2_.chapters = {{3, "three", {}}, {4, "four", {}}};
    }

    int64_t draft() { return repo_.createDraftStory(child_, "forest", "model", "v1").value; }
    bool recordFailure(int64_t id) { return repo_.recordFailure(id, "boom").ok; }
    bool retry(int64_t id) { return repo_.retryStory(id).ok; }
    Story get(int64_t id) { return *repo_.getStoryById(id).value; }
};

TEST_P(RepositoryTest, CompletedStoryKeepsAllFourChapters) {
    const auto id = draft();
    ASSERT_TRUE(repo_.commitStage1(id, stage1_, "model").ok);
    ASSERT_TRUE(repo_.commitChoiceSelection(id, "A").ok);
    ASSERT_TRUE(repo_.commitStage2(id, stage2_, "model").ok);

    const Story story = get(id);
    EXPECT_EQ(story.status, S::COMPLETED);
    ASSERT_EQ(story.chapters.size(), 4u);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(story.chapters[i].chapter_number, i + 1);
    }
}

TEST_P(RepositoryTest, FavouriteIsKeptWithoutCountingAsAChange) {
    const auto id = draft();
    const auto before = repo_.getRecoverableStories(child_).value.at(0);
    EXPECT_FALSE(before.favourite);
    ASSERT_TRUE(repo_.setFavourite(id, true).ok);
    const auto after = repo_.getRecoverableStories(child_).value.at(0);
    EXPECT_TRUE(after.favourite);
    EXPECT_EQ(after.updated_at, before.updated_at);
    ASSERT_TRUE(repo_.setFavourite(id, false).ok);
    EXPECT_FALSE(repo_.getRecoverableStories(child_).value.at(0).favourite);
    EXPECT_EQ(repo_.setFavourite(id + 100, true).error, RepoError::NotFound);
}

TEST_P(RepositoryTest, ReadingPlaceIsKeptWithoutCountingAsAChange) {
    const auto id = draft();
    ASSERT_TRUE(repo_.commitStage1(id, stage1_, "model").ok);
    const auto before = repo_.getRecoverableStories(child_).value.at(0);
    EXPECT_EQ(before.last_page, 0);
    EXPECT_TRUE(before.last_read_at.empty());

    ASSERT_TRUE(repo_.setLastPage(id, 1).ok);
    const auto after = repo_.getRecoverableStories(child_).value.at(0);
    EXPECT_EQ(after.last_page, 1);
    EXPECT_FALSE(after.last_read_at.empty());
    EXPECT_EQ(after.updated_at, before.updated_at);
    EXPECT_EQ(get(id).last_page, 1);

    EXPECT_EQ(repo_.setLastPage(id, 4).error, RepoError::ConstraintViolation);
    EXPECT_EQ(repo_.setLastPage(id, -1).error, RepoError::ConstraintViolation);
    EXPECT_EQ(repo_.setLastPage(id + 100, 0).error, RepoError::NotFound);
}

TEST_P(RepositoryTest, TheRestOfAStoryOpensAtChapterThree) {
    const auto id = draft();
    ASSERT_TRUE(repo_.commitStage1(id, stage1_, "model").ok);
    ASSERT_TRUE(repo_.commitChoiceSelection(id, "A").ok);
    ASSERT_TRUE(repo_.commitStage2(id, stage2_, "model").ok);
    EXPECT_EQ(get(id).last_page, 2);
    EXPECT_EQ(repo_.getCompletedStoriesByChild(child_).value.at(0).last_page, 2);
}

TEST_P(RepositoryTest, DeletingAStoryLeavesTheOthers) {
    const auto gone = draft();
    const auto kept = draft();
    ASSERT_TRUE(repo_.commitStage1(gone, stage1_, "model").ok);
    ASSERT_TRUE(repo_.commitStage1(kept, stage1_, "model").ok);
    ASSERT_TRUE(repo_.deleteStory(gone).ok);
    EXPECT_FALSE(repo_.getStoryById(gone).value.has_value());
    EXPECT_EQ(get(kept).chapters.size(), 2u);
    EXPECT_EQ(repo_.deleteStory(gone).error, RepoError::NotFound);
}

TEST_P(RepositoryTest, ChoiceIsPersisted) {
    const auto id = draft();
    ASSERT_TRUE(repo_.commitStage1(id, stage1_, "model").ok);
    EXPECT_EQ(get(id).selectedChoice(), nullptr);
    EXPECT_EQ(repo_.commitChoiceSelection(id, "Z").error, RepoError::ConstraintViolation);
    ASSERT_TRUE(repo_.commitChoiceSelection(id, "B").ok);
    EXPECT_EQ(repo_.commitChoiceSelection(id, "A").error, RepoError::InvalidState);

    const Story story = get(id);
    EXPECT_EQ(story.selected_choice_id, "B");
    ASSERT_NE(story.selectedChoice(), nullptr);
    EXPECT_EQ(story.selectedChoice()->branch_outline.ending_direction, "end b");
}

TEST_P(RepositoryTest, ProfileIsSavedAndUpdated) {
    ChildProfile profile = *repo_.getChildProfile(child_).value;
    EXPECT_EQ(profile.name, "Aarav");

    profile.age = 7;
    EXPECT_EQ(repo_.saveChildProfile(profile).value, child_);
    EXPECT_EQ(repo_.getChildProfile(child_).value->age, 7);
    EXPECT_EQ(repo_.getDefaultChildProfile().value->id, child_);

    profile.id = 999;
    EXPECT_EQ(repo_.saveChildProfile(profile).error, RepoError::NotFound);
    EXPECT_FALSE(repo_.getChildProfile(999).value.has_value());
}

TEST_P(RepositoryTest, ProfilesAreListedAndDeletedWithTheirStories) {
    ChildProfile other;
    other.name = "Arjun";
    other.age = 3;
    other.language = "English";
    other.pronoun = "he";
    const int64_t second = repo_.saveChildProfile(other).value;
    const int64_t mine = repo_.createDraftStory(child_, "forest", "model", "v1").value;
    const int64_t theirs = repo_.createDraftStory(second, "forest", "model", "v1").value;

    auto listed = repo_.listChildProfiles();
    ASSERT_EQ(listed.value.size(), 2u);
    EXPECT_EQ(listed.value[0].id, child_);
    EXPECT_EQ(listed.value[1].pronoun, "he");

    ASSERT_TRUE(repo_.deleteChildProfile(second).ok);
    EXPECT_EQ(repo_.listChildProfiles().value.size(), 1u);
    EXPECT_FALSE(repo_.getStoryById(theirs).value.has_value());
    EXPECT_TRUE(repo_.getStoryById(mine).value.has_value());
    EXPECT_EQ(repo_.deleteChildProfile(second).error, RepoError::NotFound);

    ASSERT_TRUE(repo_.deleteAllData().ok);
    EXPECT_TRUE(repo_.listChildProfiles().value.empty());
    EXPECT_FALSE(repo_.getStoryById(mine).value.has_value());
}

TEST_P(RepositoryTest, UnknownIdsAreReported) {
    EXPECT_FALSE(repo_.createDraftStory(999, "forest", "model", "v1").ok);
    EXPECT_FALSE(repo_.getStoryById(999).value.has_value());
    EXPECT_EQ(repo_.commitChoiceSelection(999, "A").error, RepoError::NotFound);
    EXPECT_EQ(repo_.retryStory(999).error, RepoError::NotFound);
}

TEST_P(RepositoryTest, FailureIsRecorded) {
    const auto id = draft();
    ASSERT_TRUE(recordFailure(id));
    const Story story = get(id);
    EXPECT_EQ(story.status, S::FAILED);
    EXPECT_EQ(story.last_error, "boom");
    EXPECT_EQ(story.retry_count, 1);
}

TEST_P(RepositoryTest, BlockedStoryIsNeitherRecoverableNorRetryable) {
    const auto id = draft();
    ASSERT_TRUE(repo_.recordBlocked(id, "unsafe").ok);
    EXPECT_EQ(get(id).status, S::BLOCKED);
    EXPECT_EQ(get(id).last_error, "unsafe");
    EXPECT_TRUE(repo_.getRecoverableStories(child_).value.empty());
    EXPECT_FALSE(retry(id));
    EXPECT_FALSE(recordFailure(id));
    EXPECT_FALSE(repo_.commitStage1(id, stage1_, "model").ok);
}

TEST_P(RepositoryTest, DraftIsRecoverableUntilCompleted) {
    const auto id = draft();
    EXPECT_EQ(repo_.getRecoverableStories(child_).value.size(), 1u);
    ASSERT_TRUE(repo_.commitStage1(id, stage1_, "model").ok);
    ASSERT_TRUE(repo_.commitChoiceSelection(id, "A").ok);
    stage2_.summary = "The whole story.";
    ASSERT_TRUE(repo_.commitStage2(id, stage2_, "model").ok);
    EXPECT_TRUE(repo_.getRecoverableStories(child_).value.empty());

    const auto library = repo_.getCompletedStoriesByChild(child_).value;
    ASSERT_EQ(library.size(), 1u);
    EXPECT_EQ(library[0].id, id);
    EXPECT_EQ(library[0].title, "Title");
    EXPECT_EQ(library[0].summary, "The whole story.");
}

TEST_P(RepositoryTest, OnlyFailedStoriesCanBeRetried) {
    const auto id = draft();
    EXPECT_FALSE(retry(id));
    ASSERT_TRUE(repo_.commitStage1(id, stage1_, "model").ok);
    EXPECT_FALSE(retry(id));
    EXPECT_FALSE(recordFailure(id));
}

TEST_P(RepositoryTest, FailedStage1RetriesAsStage1) {
    const auto id = draft();
    ASSERT_TRUE(recordFailure(id));
    ASSERT_TRUE(retry(id));
    EXPECT_EQ(get(id).status, S::DRAFT);
}

TEST_P(RepositoryTest, FailedStage2RetriesWithSameChoice) {
    const auto id = draft();
    ASSERT_TRUE(repo_.commitStage1(id, stage1_, "model").ok);
    ASSERT_TRUE(repo_.commitChoiceSelection(id, "A").ok);
    ASSERT_TRUE(recordFailure(id));
    ASSERT_TRUE(retry(id));
    EXPECT_EQ(get(id).status, S::STAGE2_GENERATING);
    EXPECT_EQ(get(id).selected_choice_id, "A");
    EXPECT_TRUE(repo_.commitStage2(id, stage2_, "model").ok);
}

TEST_P(RepositoryTest, CompletedStoryIsImmutable) {
    const auto id = draft();
    ASSERT_TRUE(repo_.commitStage1(id, stage1_, "model").ok);
    ASSERT_TRUE(repo_.commitChoiceSelection(id, "A").ok);
    ASSERT_TRUE(repo_.commitStage2(id, stage2_, "model").ok);
    EXPECT_FALSE(repo_.commitStage2(id, stage2_, "model").ok);
    EXPECT_FALSE(recordFailure(id));
    EXPECT_FALSE(retry(id));
}

TEST_P(RepositoryTest, SavesChangesAndDeletesAThemeNothingUses) {
    const auto id = repo_.saveTheme({0, "Village", "A well", "gentle", "leaf"}).value;
    ASSERT_TRUE(repo_.saveTheme({id, "City", "A bus", "funny", "boat"}).ok);
    EXPECT_EQ(repo_.listThemes().value.at(0).name, "City");

    ASSERT_TRUE(repo_.deleteTheme(id).ok);
    EXPECT_TRUE(repo_.listThemes().value.empty());
    EXPECT_EQ(repo_.deleteTheme(id).error, RepoError::NotFound);
    EXPECT_EQ(repo_.saveTheme({id, "City", "A bus", "funny", "boat"}).error, RepoError::NotFound);
}

TEST_P(RepositoryTest, ADeletedThemeStaysWhileAStoryUsesIt) {
    const auto id = repo_.saveTheme({0, "Village", "A well", "gentle", "leaf"}).value;
    const auto story =
        repo_.createDraftStory(child_, "custom-" + std::to_string(id), "model", "v5").value;

    ASSERT_TRUE(repo_.deleteTheme(id).ok);
    ASSERT_EQ(repo_.listThemes().value.size(), 1u);
    EXPECT_TRUE(repo_.listThemes().value[0].deleted);

    ASSERT_TRUE(repo_.deleteStory(story).ok);
    EXPECT_TRUE(repo_.listThemes().value.empty());
}

TEST_P(RepositoryTest, DeletingAllDataRemovesThemes) {
    ASSERT_TRUE(repo_.saveTheme({0, "Village", "A well", "gentle", "leaf"}).ok);
    ASSERT_TRUE(repo_.deleteAllData().ok);
    EXPECT_TRUE(repo_.listThemes().value.empty());
}

TEST_P(RepositoryTest, AddsUpUsageByStageRoleAndModel) {
    using R = UsageRole;
    ASSERT_TRUE(repo_.recordUsage({7, 2, 1, R::Writer, {"a", 1, 0, 1, 0}}).ok);
    ASSERT_TRUE(repo_.recordUsage({7, 1, 1, R::Judge, {"j", 30, 0, 0, 0}}).ok);
    ASSERT_TRUE(repo_.recordUsage({7, 1, 1, R::Writer, {"a", 100, 10, 20, 5}}).ok);
    ASSERT_TRUE(repo_.recordUsage({7, 1, 2, R::Writer, {"a", 200, 20, 40, 10}}).ok);
    ASSERT_TRUE(repo_.recordUsage({8, 1, 1, R::Writer, {"a", 1000, 0, 1, 0}}).ok);

    const auto story = repo_.getStoryUsage(7).value;
    ASSERT_EQ(story.size(), 3u);
    EXPECT_EQ(story[0].stage, 1);
    EXPECT_EQ(story[0].role, R::Writer);
    EXPECT_EQ(story[0].tokens.input_tokens, 300);
    EXPECT_EQ(story[0].tokens.cached_tokens, 30);
    EXPECT_EQ(story[0].tokens.output_tokens, 60);
    EXPECT_EQ(story[0].tokens.thought_tokens, 15);
    EXPECT_EQ(story[1].role, R::Judge);
    EXPECT_EQ(story[2].stage, 2);

    const auto total = repo_.getTotalUsage().value;
    ASSERT_EQ(total.size(), 2u);
    EXPECT_EQ(total[0].tokens.input_tokens, 1301);
}

TEST_P(RepositoryTest, UsageOutlivesEveryKindOfDelete) {
    const auto story = repo_.createDraftStory(child_, "magical_forest", "model", "v5").value;
    ASSERT_TRUE(repo_.recordUsage({story, 1, 1, UsageRole::Writer, {"a", 5, 0, 1, 0}}).ok);

    ASSERT_TRUE(repo_.deleteStory(story).ok);
    EXPECT_EQ(repo_.getTotalUsage().value.size(), 1u);
    ASSERT_TRUE(repo_.deleteChildProfile(child_).ok);
    ASSERT_TRUE(repo_.deleteAllData().ok);
    EXPECT_EQ(repo_.getTotalUsage().value.size(), 1u);
}

TEST_P(RepositoryTest, ADraftHasFeaturesAndTheFirstHalfTagsThem) {
    const auto id = draft();
    auto features = repo_.getFeatures(id).value;
    ASSERT_TRUE(features.has_value());
    EXPECT_EQ(features->child_id, child_);
    EXPECT_EQ(features->theme, "forest");
    EXPECT_EQ(features->source, "parent");
    EXPECT_EQ(features->problem_kind, "");

    stage1_.problem_kind = "shy";
    stage1_.friend_kind = "frog";
    ASSERT_TRUE(repo_.commitStage1(id, stage1_, "model").ok);
    ASSERT_TRUE(repo_.setFavourite(id, true).ok);
    features = repo_.getFeatures(id).value;
    EXPECT_EQ(features->problem_kind, "shy");
    EXPECT_EQ(features->friend_kind, "frog");
    EXPECT_TRUE(features->favourite);
}

TEST_P(RepositoryTest, FeaturesOutliveTheirStoryButNotTheirChild) {
    const auto first = draft();
    const auto second = draft();
    ASSERT_TRUE(repo_.deleteStory(first).ok);
    auto found = repo_.listFeatures(child_).value;
    ASSERT_EQ(found.size(), 2u);
    EXPECT_EQ(found[0].story_id, first);

    ASSERT_TRUE(repo_.forgetStory(second).ok);
    EXPECT_TRUE(repo_.forgetStory(second).ok);
    EXPECT_EQ(repo_.listFeatures(child_).value.size(), 1u);

    ASSERT_TRUE(repo_.deleteChildProfile(child_).ok);
    EXPECT_TRUE(repo_.listFeatures(child_).value.empty());
}

TEST_P(RepositoryTest, DeletingAllDataRemovesFeatures) {
    const auto id = draft();
    ASSERT_TRUE(repo_.deleteAllData().ok);
    EXPECT_FALSE(repo_.getFeatures(id).value.has_value());
}

TEST_P(RepositoryTest, KeepsTheLatestRatingAndCountsFinishes) {
    const auto id = draft();
    ASSERT_TRUE(repo_.commitStage1(id, stage1_, "model").ok);
    ASSERT_TRUE(repo_.commitChoiceSelection(id, "A").ok);
    ASSERT_TRUE(repo_.commitStage2(id, stage2_, "model").ok);

    ASSERT_TRUE(repo_.setRating(id, "no").ok);
    ASSERT_TRUE(repo_.setRating(id, "loved").ok);
    EXPECT_EQ(repo_.setRating(id, "superb").error, RepoError::ConstraintViolation);
    ASSERT_TRUE(repo_.addFinish(id).ok);
    ASSERT_TRUE(repo_.addFinish(id).ok);
    EXPECT_EQ(repo_.getCompletedStoriesByChild(child_).value.at(0).rating, "loved");

    ASSERT_TRUE(repo_.deleteStory(id).ok);
    const auto features = repo_.getFeatures(id).value;
    ASSERT_TRUE(features.has_value());
    EXPECT_EQ(features->rating, "loved");
    EXPECT_EQ(features->finishes, 2);
}

TEST_P(RepositoryTest, RatingOrFinishingAnUnknownStoryIsReported) {
    EXPECT_EQ(repo_.setRating(99, "ok").error, RepoError::NotFound);
    EXPECT_EQ(repo_.addFinish(99).error, RepoError::NotFound);
}

INSTANTIATE_TEST_SUITE_P(Storage, RepositoryTest, ::testing::Values(
    RepositoryFactory{"Sqlite", []() -> std::unique_ptr<IStoryRepository> {
        return std::make_unique<SqliteStoryRepository>(":memory:");
    }}));
