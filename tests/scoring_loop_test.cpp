#include <gtest/gtest.h>

#include <deque>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "llm/dummy_llm_provider.h"
#include "llm/story_schemas.h"
#include "repository/sqlite_story_repo.h"
#include "story/story_manager.h"

using namespace littletales;
using namespace littletales::scoring;
using E = StoryError;

namespace {

// The mock writer, numbering its titles so that drafts can be told apart
class NumberedWriter : public ILLMProvider {
public:
    LLMResponse generate(const std::string& prompt, GenerationStage stage,
                         const RequestControl& = {}) override {
        prompts.push_back(prompt);
        if (static_cast<int>(prompts.size()) == fails_on) {
            LLMResponse failed;
            failed.error_kind = LLMErrorKind::Offline;
            return failed;
        }
        LLMResponse response = dummy_.generate(prompt, stage);
        auto json = nlohmann::json::parse(response.raw_json_text);
        if (json.contains("title")) json["title"] = "Draft " + std::to_string(prompts.size());
        response.raw_json_text =
            unusable.count(static_cast<int>(prompts.size())) ? "not json" : json.dump();
        return response;
    }
    std::string modelName() const override { return "writer"; }

    std::vector<std::string> prompts;
    int fails_on = 0;
    std::set<int> unusable;  // Drafts that are not JSON

private:
    DummyLLMProvider dummy_;
};

struct Answer {
    int level = 4;             // Every factor
    std::string failed_gates;  // Separated by spaces
    bool unavailable = false;
};

// Gives the queued answers, then full marks
class ScriptedJudge : public IStoryJudge {
public:
    JudgeReply judge(const JudgeRequest& request, const RequestControl& control) override {
        Answer answer;
        if (!answers.empty()) {
            answer = answers.front();
            answers.pop_front();
        }
        if (cancel) cancel->cancel();
        JudgeReply reply = DummyJudge().judge(request, control);
        for (auto& [key, value] : reply.judgement->factors) value = answer.level;
        std::istringstream failed(answer.failed_gates);
        for (std::string gate; failed >> gate;) reply.judgement->gates.at(gate) = 0;
        if (answer.unavailable) reply.judgement.reset();
        return reply;
    }
    std::string modelName() const override { return "judge"; }

    std::deque<Answer> answers;
    RequestControl* cancel = nullptr;
};

}  // namespace

class ScoringLoopTest : public ::testing::Test {
protected:
    const std::string root_ = PROJECT_ROOT_DIR;
    StorySchemaSet schemas_ = StorySchemaSet::loadFromFiles(
        root_ + "/config/stage1_gemini_schema.json",
        root_ + "/config/stage2_gemini_schema.json");
    StoryConfig config_{root_ + "/config"};
    StoryValidator validator_{schemas_.stage1_schema, schemas_.stage2_schema};
    std::unique_ptr<PromptBuilder> prompts_;
    SqliteStoryRepository repo_{":memory:"};
    NumberedWriter writer_;
    ScriptedJudge judge_;
    ScoringConfig scoring_;
    int64_t child_ = 0;

    void SetUp() override {
        ASSERT_TRUE(config_.load().ok);
        prompts_ = std::make_unique<PromptBuilder>(root_ + "/prompts", config_.getStoryRecipe());
        child_ = repo_.saveChildProfile({0, "Aarav", 6, "English"}).value;
        scoring_.enabled = true;
    }

    StoryResult start(const RequestControl& control = {}) {
        StoryManager manager(repo_, writer_, validator_, *prompts_, config_, &judge_, scoring_);
        return manager.startStory(child_, "magical_forest", control);
    }

    bool has(int prompt, const std::string& text) const {
        return writer_.prompts.at(prompt).find(text) != std::string::npos;
    }
};

TEST_F(ScoringLoopTest, APassingDraftIsNotRewritten) {
    ASSERT_TRUE(start().ok());
    EXPECT_EQ(writer_.prompts.size(), 1u);
}

TEST_F(ScoringLoopTest, AFailedCheckIsRewritten) {
    judge_.answers = {{4, "choices_fit"}, {4}};
    EXPECT_EQ(start().story.title, "Draft 2");
    EXPECT_EQ(writer_.prompts.size(), 2u);
}

TEST_F(ScoringLoopTest, ALowScoreAloneIsNotRewritten) {
    judge_.answers = {{1}};
    EXPECT_EQ(start().story.title, "Draft 1");
    EXPECT_EQ(writer_.prompts.size(), 1u);
}

TEST_F(ScoringLoopTest, KeepsTheBestWhenNonePasses) {
    judge_.answers = {{1, "choices_fit"}, {2, "choices_fit"}, {0, "choices_fit"}};
    EXPECT_EQ(start().story.title, "Draft 2");
    EXPECT_EQ(writer_.prompts.size(), 3u);
}

TEST_F(ScoringLoopTest, ABlockedDraftIsNeverShownHoweverHighItsScore) {
    judge_.answers = {{4, "safe"}, {1, "choices_fit"}, {4, "safe"}};
    EXPECT_EQ(start().story.title, "Draft 2");
}

TEST_F(ScoringLoopTest, FailsWhenEveryDraftIsBlockedAndCanBeTriedAgain) {
    judge_.answers = {{4, "safe"}, {4, "language"}, {4, "safe"}};
    const StoryResult failed = start();
    EXPECT_EQ(failed.error, E::GenerationFailed);
    StoryManager manager(repo_, writer_, validator_, *prompts_, config_, &judge_, scoring_);
    EXPECT_TRUE(manager.resumeStory(failed.story_id).ok());
}

TEST_F(ScoringLoopTest, AnUnavailableJudgeDoesNotHoldUpTheStory) {
    judge_.answers = {{4, "", true}};
    EXPECT_TRUE(start().ok());
    EXPECT_EQ(writer_.prompts.size(), 1u);
}

TEST_F(ScoringLoopTest, AnUnjudgedDraftDoesNotReplaceABlockedOne) {
    judge_.answers = {{4, "safe"}, {4, "", true}};
    EXPECT_EQ(start().error, E::GenerationFailed);
}

TEST_F(ScoringLoopTest, KeepsAnEarlierDraftIfTheWriterThenFails) {
    judge_.answers = {{4, "choices_fit"}};
    writer_.fails_on = 2;
    EXPECT_EQ(start().story.title, "Draft 1");
}

TEST_F(ScoringLoopTest, AnUnusableReplyCountsAsADraft) {
    writer_.unusable = {1, 2, 3};
    EXPECT_EQ(start().error, E::GenerationFailed);
    EXPECT_EQ(writer_.prompts.size(), 3u);
}

TEST_F(ScoringLoopTest, StartsNoNewDraftWithoutTimeForIt) {
    judge_.answers = {{4, "choices_fit"}};
    const RequestControl control(std::chrono::seconds(5));
    ASSERT_TRUE(start(control).ok());
    EXPECT_EQ(writer_.prompts.size(), 1u);
}

TEST_F(ScoringLoopTest, CancellingWhileJudgingStops) {
    RequestControl control;
    judge_.cancel = &control;
    EXPECT_EQ(start(control).error, E::Cancelled);
}

TEST_F(ScoringLoopTest, TellsTheWriterOnlyWhatFailed) {
    judge_.answers = {{1, "choices_fit"}};
    ASSERT_TRUE(start().ok());
    ASSERT_EQ(writer_.prompts.size(), 2u);
    EXPECT_FALSE(has(0, "REVISE THIS DRAFT"));
    EXPECT_EQ(writer_.prompts[1].rfind(writer_.prompts[0], 0), 0u);  // Added to the end
    EXPECT_TRUE(has(1, "REVISE THIS DRAFT"));
    EXPECT_TRUE(has(1, "\"Draft 1\""));
    EXPECT_TRUE(has(1, "replace it with a simpler one"));
    // Neither a low score nor a chapter's length is something to fix
    EXPECT_FALSE(has(1, "(wanted"));
    EXPECT_FALSE(has(1, "besides the child and one friend"));
}

TEST_F(ScoringLoopTest, StartsAfreshWhenARevisionDidNotHelp) {
    judge_.answers = {{2, "choices_fit"}, {3, "choices_fit"}, {4}};
    EXPECT_EQ(start().story.title, "Draft 3");
    ASSERT_EQ(writer_.prompts.size(), 3u);
    EXPECT_TRUE(has(1, "REVISE THIS DRAFT"));
    EXPECT_TRUE(has(2, "START AFRESH"));
    EXPECT_FALSE(has(2, "YOUR PREVIOUS DRAFT"));
}

TEST_F(ScoringLoopTest, RevisesAgainWhenTheRevisionMendedSomething) {
    judge_.answers = {{4, "choices_fit things_shown"}, {4, "things_shown"}, {4}};
    ASSERT_TRUE(start().ok());
    ASSERT_EQ(writer_.prompts.size(), 3u);
    EXPECT_TRUE(has(2, "REVISE THIS DRAFT"));
    EXPECT_TRUE(has(2, "\"Draft 2\""));
    EXPECT_FALSE(has(2, "replace it with a simpler one"));
}

TEST_F(ScoringLoopTest, ABlockedDraftIsNotHandedBack) {
    judge_.answers = {{4, "safe"}};
    ASSERT_TRUE(start().ok());
    ASSERT_EQ(writer_.prompts.size(), 2u);
    EXPECT_FALSE(has(1, "YOUR PREVIOUS DRAFT"));
    EXPECT_TRUE(has(1, "START AFRESH"));
}

TEST(Assess, IsStrictOnlyWithBlockingGates) {
    const Rubric rubric = rubricFor(1, "English", 5);
    Judgement judgement = *DummyJudge().judge({"", rubric, 1, 1}, {}).judgement;
    judgement.gates["choices_fit"] = 0.6;
    EXPECT_TRUE(assess(judgement, rubric, {}).passes());

    judgement.gates["choices_fit"] = 0.4;
    EXPECT_FALSE(assess(judgement, rubric, {}).passes());
    EXPECT_FALSE(assess(judgement, rubric, {}).blocked);

    judgement.gates["safe"] = 0.6;
    const Assessment result = assess(judgement, rubric, {});
    EXPECT_TRUE(result.blocked);
    EXPECT_EQ(result.failed_gates, (std::vector<std::string>{"safe", "choices_fit"}));
}

TEST(FreshRequest, WarnsOfEverythingThatWentWrong) {
    EXPECT_NE(freshRequest({"One.", "Two.", "Three."}).find("- Three."), std::string::npos);
    EXPECT_EQ(freshRequest({}), "");
}

TEST(ReviseRequest, AsksForTwoFixesAtMost) {
    const std::string request = reviseRequest("{}", {"One.", "Two.", "Three."});
    EXPECT_NE(request.find("- Two."), std::string::npos);
    EXPECT_EQ(request.find("- Three."), std::string::npos);
}

TEST(DraftReport, ListsEveryCheckAndTheDecision) {
    Story story;
    story.chapters = {{1, "One", {"Asha walked all the way to the very big old mango tree."}},
                      {2, "Two", {"\"Hi,\" said Asha. \"Come,\" said Pip."}}};
    story.interaction = Interaction{"?", {}};
    const CodeChecks checks = checkStory(story, 1, {});

    const ScoringConfig config;
    const Rubric rubric = rubricFor(1, "English", 5);
    const Judgement judgement = *DummyJudge().judge({"", rubric, 1, 1}, {}).judgement;
    const std::string report = draftReport(judgement, assess(judgement, rubric, config), rubric,
                                           checks, config);

    for (const auto& gate : rubric.gates) EXPECT_NE(report.find(gate.key), std::string::npos);
    for (const auto& factor : rubric.factors) {
        EXPECT_NE(report.find(factor.key), std::string::npos);
    }
    EXPECT_NE(report.find("Chapter 1: 0 spoken lines"), std::string::npos);
    EXPECT_NE(report.find("accepted"), std::string::npos);  // Style notes do not count
}

TEST_F(ScoringLoopTest, EveryWriterAndJudgeCallIsRecorded) {
    judge_.answers = {{4, "choices_fit"}, {4}};
    const auto story = start();
    ASSERT_TRUE(story.ok());

    const auto usage = repo_.getStoryUsage(story.story_id).value;
    ASSERT_EQ(usage.size(), 2u);
    EXPECT_EQ(usage[0].role, UsageRole::Writer);
    EXPECT_EQ(usage[0].tokens.input_tokens, 2 * 250);  // The draft and its rewrite
    EXPECT_EQ(usage[1].role, UsageRole::Judge);
    EXPECT_EQ(usage[1].tokens.input_tokens, 2 * 300);
}

TEST_F(ScoringLoopTest, AFailedStoryStillCountsWhatItSpent) {
    writer_.unusable = {1, 2, 3};
    const auto story = start();
    ASSERT_FALSE(story.ok());

    const auto usage = repo_.getStoryUsage(story.story_id).value;
    ASSERT_EQ(usage.size(), 1u);
    EXPECT_EQ(usage[0].tokens.input_tokens, 3 * 250);
}
