#include <gtest/gtest.h>
#include "llm/dummy_llm_provider.h"
#include "llm/story_schemas.h"
#include "repository/sqlite_story_repo.h"
#include "story/story_manager.h"

#include <deque>

using namespace littletales;
using E = StoryError;
using S = StoryStatus;

namespace {

// Returns the queued replies first, then behaves like the mock provider.
class ScriptedProvider : public ILLMProvider {
public:
    LLMResponse generate(const std::string& prompt, GenerationStage stage,
                         const RequestControl& = {}) override {
        prompts.push_back(prompt);
        if (queued.empty()) {
            return dummy_.generate(prompt, stage);
        }
        const LLMResponse response = queued.front();
        queued.pop_front();
        return response;
    }
    std::string modelName() const override { return "primary"; }

    void queueInvalid() {
        LLMResponse response;
        response.success = true;
        response.raw_json_text = "not json";
        queued.push_back(response);
    }
    void queueError(LLMErrorKind kind) {
        LLMResponse response;
        response.error_kind = kind;
        response.error_message = "model error";
        queued.push_back(response);
    }

    std::deque<LLMResponse> queued;
    std::vector<std::string> prompts;

private:
    DummyLLMProvider dummy_;
};

}  // namespace

class StoryManagerTest : public ::testing::Test {
protected:
    const std::string root_ = PROJECT_ROOT_DIR;
    StorySchemaSet schemas_ = StorySchemaSet::loadFromFiles(
        root_ + "/config/stage1_gemini_schema.json",
        root_ + "/config/stage2_gemini_schema.json");
    StoryConfig config_{root_ + "/config"};
    StoryValidator validator_{schemas_.stage1_schema, schemas_.stage2_schema};
    std::unique_ptr<PromptBuilder> prompts_;
    std::unique_ptr<StoryManager> manager_;
    SqliteStoryRepository repo_{":memory:"};
    ScriptedProvider llm_;
    int64_t child_ = 0;

    void SetUp() override {
        ASSERT_TRUE(config_.load().ok);
        prompts_ = std::make_unique<PromptBuilder>(root_ + "/prompts", config_.getStoryRecipe());
        manager_ = std::make_unique<StoryManager>(repo_, llm_, validator_, *prompts_, config_);
        child_ = repo_.saveChildProfile({0, "Aarav", 6, "English"}).value;
    }

    StoryResult start() { return manager_->startStory(child_, "magical_forest"); }
    Story saved(int64_t id) { return *repo_.getStoryById(id).value; }
};

TEST_F(StoryManagerTest, CompletesAStoryForEachChoice) {
    for (const auto& [choice, title] : {std::pair<std::string, std::string>{"A", "The Singing Frog"},
                                        {"B", "The Wise Owl's Teacup"}}) {
        const StoryResult intro = start();
        ASSERT_TRUE(intro.ok()) << intro.message;
        EXPECT_EQ(intro.story.status, S::WAITING_FOR_CHOICE);
        EXPECT_EQ(intro.story.generation_model, "dummy-mock-v1");

        const StoryResult done = manager_->chooseBranch(intro.story_id, choice);
        ASSERT_TRUE(done.ok()) << done.message;
        EXPECT_EQ(done.story.status, S::COMPLETED);
        ASSERT_EQ(done.story.chapters.size(), 4u);
        EXPECT_EQ(done.story.chapters[2].title, title);
        EXPECT_EQ(done.story.continuation_model, "dummy-mock-v1");
    }
}

TEST_F(StoryManagerTest, Stage2PromptCarriesAgeThemeAndTheStorySoFar) {
    const StoryResult intro = start();
    ASSERT_TRUE(manager_->chooseBranch(intro.story_id, "A").ok());
    const std::string& prompt = llm_.prompts.back();
    EXPECT_NE(prompt.find("Age: 6 years old"), std::string::npos);
    EXPECT_NE(prompt.find(config_.getThemeById("magical_forest")->tone), std::string::npos);
    EXPECT_NE(prompt.find(intro.story.chapters[1].paragraphs[2]), std::string::npos);
    EXPECT_EQ(prompt.find("{{"), std::string::npos);
}

TEST_F(StoryManagerTest, TellsTheWriterWhatThisChildHasHeardWithThisTheme) {
    const auto told = [&](int64_t child, const std::string& theme, const std::string& summary) {
        const int64_t id = repo_.createDraftStory(child, theme, "model", "v8").value;
        Stage1Payload payload = validator_.validateStage1(
            DummyLLMProvider().generate("", GenerationStage::STAGE_1_INTRO).raw_json_text).value;
        payload.summary = summary;
        EXPECT_TRUE(repo_.commitStage1(id, payload, "model").ok);
    };
    const int64_t sibling = repo_.saveChildProfile({0, "Maya", 5, "English"}).value;
    told(sibling, "magical_forest", "Sibling story.");
    told(child_, "space_exploration", "Moon story.");
    for (int i = 1; i <= 7; ++i) {
        told(child_, "magical_forest", "Garden story " + std::to_string(i) + ".");
    }

    ASSERT_TRUE(start().ok());
    const std::string& prompt = llm_.prompts.back();
    EXPECT_NE(prompt.find("- Garden story 7.\n- Garden story 6."), std::string::npos);
    EXPECT_NE(prompt.find("Garden story 2."), std::string::npos);
    EXPECT_EQ(prompt.find("Garden story 1."), std::string::npos);  // Only the latest six
    EXPECT_EQ(prompt.find("Moon story."), std::string::npos);
    EXPECT_EQ(prompt.find("Sibling story."), std::string::npos);
}

TEST_F(StoryManagerTest, RegeneratesOneInvalidReply) {
    llm_.queueInvalid();
    EXPECT_TRUE(start().ok());
    EXPECT_EQ(llm_.prompts.size(), 2u);
}

TEST_F(StoryManagerTest, FailsAfterTwoInvalidRepliesThenResumes) {
    llm_.queueInvalid();
    llm_.queueInvalid();
    const StoryResult failed = start();
    EXPECT_EQ(failed.error, E::GenerationFailed);
    ASSERT_GT(failed.story_id, 0);
    EXPECT_EQ(saved(failed.story_id).status, S::FAILED);
    EXPECT_EQ(saved(failed.story_id).retry_count, 1);
    EXPECT_FALSE(saved(failed.story_id).last_error.empty());

    const StoryResult resumed = manager_->resumeStory(failed.story_id);
    ASSERT_TRUE(resumed.ok()) << resumed.message;
    EXPECT_EQ(resumed.story.status, S::WAITING_FOR_CHOICE);
    EXPECT_TRUE(resumed.story.last_error.empty());
}

TEST_F(StoryManagerTest, ModelErrorsAndBlocksAreNotRepeated) {
    llm_.queueError(LLMErrorKind::Blocked);
    EXPECT_EQ(start().error, E::Blocked);
    llm_.queueError(LLMErrorKind::Transient);
    EXPECT_EQ(start().error, E::GenerationFailed);
    EXPECT_EQ(llm_.prompts.size(), 2u);
}

TEST_F(StoryManagerTest, BlockedStoryIsNeverSentAgain) {
    llm_.queueError(LLMErrorKind::Blocked);
    const StoryResult blocked = start();
    EXPECT_EQ(saved(blocked.story_id).status, S::BLOCKED);
    EXPECT_EQ(manager_->resumeStory(blocked.story_id).error, E::Blocked);
    EXPECT_EQ(llm_.prompts.size(), 1u);
}

TEST_F(StoryManagerTest, FailedStage2ResumesWithTheSameChoice) {
    const StoryResult intro = start();
    llm_.queueError(LLMErrorKind::Transient);
    EXPECT_EQ(manager_->chooseBranch(intro.story_id, "B").error, E::GenerationFailed);
    EXPECT_EQ(manager_->chooseBranch(intro.story_id, "A").error, E::InvalidState);

    const StoryResult resumed = manager_->resumeStory(intro.story_id);
    ASSERT_TRUE(resumed.ok()) << resumed.message;
    EXPECT_EQ(resumed.story.selected_choice_id, "B");
    EXPECT_EQ(resumed.story.chapters[2].title, "The Wise Owl's Teacup");
    EXPECT_EQ(llm_.prompts[1], llm_.prompts[2]);
}

TEST_F(StoryManagerTest, ResumingAWaitingOrCompletedStoryCallsNoModel) {
    const StoryResult intro = start();
    EXPECT_EQ(repo_.getRecoverableStories(child_).value.size(), 1u);
    EXPECT_TRUE(manager_->resumeStory(intro.story_id).ok());
    ASSERT_TRUE(manager_->chooseBranch(intro.story_id, "A").ok());
    EXPECT_TRUE(manager_->resumeStory(intro.story_id).ok());
    EXPECT_EQ(llm_.prompts.size(), 2u);
}

TEST_F(StoryManagerTest, RejectsUnknownInputs) {
    EXPECT_EQ(manager_->startStory(999, "magical_forest").error, E::ProfileNotFound);
    EXPECT_EQ(manager_->startStory(child_, "nowhere").error, E::ThemeNotFound);
    EXPECT_EQ(manager_->resumeStory(999).error, E::StoryNotFound);
    EXPECT_EQ(manager_->chooseBranch(999, "A").error, E::StoryNotFound);
    const StoryResult intro = start();
    EXPECT_EQ(manager_->chooseBranch(intro.story_id, "Z").error, E::InvalidChoice);
    EXPECT_EQ(saved(intro.story_id).status, S::WAITING_FOR_CHOICE);
}
