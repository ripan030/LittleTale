#include <gtest/gtest.h>

#include <fstream>
#include <sstream>

#include "llm/dummy_llm_provider.h"
#include "llm/story_schemas.h"
#include "story/story_manager.h"
#include "temp_dir.h"

using namespace littletales;
using namespace littletales::scoring;

namespace {

ScoringConfig load(const std::string& text) {
    const TempDir dir;
    const std::string path = dir.file("scoring.json");
    std::ofstream(path) << text;
    return loadScoringConfig(path);
}

}  // namespace

TEST(ScoringConfig, ShippedFileLoadsAndIsOn) {
    const ScoringConfig config =
        loadScoringConfig(std::string(PROJECT_ROOT_DIR) + "/config/scoring.json");
    EXPECT_TRUE(config.enabled);
    EXPECT_DOUBLE_EQ(config.minimumFor("safe"), 0.8);
    EXPECT_DOUBLE_EQ(config.minimumFor("solution_works"), 0.5);
    EXPECT_DOUBLE_EQ(config.minimumFor("safe_to_copy"), 0.5);  // Its own
    EXPECT_TRUE(config.blocks("safe_to_copy"));
    EXPECT_FALSE(config.gates.at("two_characters").blocking);
}

TEST(ScoringConfig, NoFileMeansOff) {
    EXPECT_FALSE(loadScoringConfig("/nonexistent/scoring.json").enabled);
}

TEST(ScoringConfig, RefusesMistakes) {
    for (const std::string bad :
         {"nonsense", R"({"max_draft": 3})", R"({"max_drafts": 0})", R"({"gate_minimum": 2})",
          R"({"judge_model": "gemini-3.5-flash-lite"})", R"({"gates": {"saef": {}}})",
          R"({"gates": {"safe": {"minimum": 2}}})",
          R"({"weights": {"logic":0,"easy_language":0,"flow":0,"charm":0,
                          "child_role":0,"choices":0,"ending":0}})"}) {
        EXPECT_THROW(load(bad), std::runtime_error) << bad;
    }
}

TEST(ScoringConfig, ShapesTheRubric) {
    const ScoringConfig config =
        load(R"({"gates": {"language": {"enabled": false}}, "weights": {"charm": 0}})");
    const Rubric rubric = configuredRubric(1, "English", 5, config);
    EXPECT_EQ(rubric.gates.size(), rubricFor(1, "English", 5).gates.size() - 1);
    EXPECT_EQ(rubric.factors.size(), 5u);

    Judgement full;
    for (const auto& factor : rubric.factors) full.factors[factor.key] = kLevels - 1;
    EXPECT_DOUBLE_EQ(totalScore(full, rubric), 100);  // Though the weights add up to 85
}

TEST(Judge, TheLogShowsWhatWentInAndCameOut) {
    auto out = std::make_shared<std::ostringstream>();
    LoggingJudge judge(std::make_unique<DummyJudge>(), out);
    judge.judge({"the story text", rubricFor(2, "English", 5), 2, 1}, {});
    judge.note("accepted");

    const std::string log = out->str();
    EXPECT_NE(log.find("JUDGE INPUT (stage 2, draft 1, dummy-judge-v1)"), std::string::npos);
    EXPECT_NE(log.find("the story text"), std::string::npos);
    EXPECT_NE(log.find("followed_choice"), std::string::npos);
    EXPECT_NE(log.find("JUDGE OUTPUT"), std::string::npos);
    EXPECT_NE(log.find("VERDICT: accepted"), std::string::npos);
}
