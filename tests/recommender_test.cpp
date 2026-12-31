#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <set>

#include "recommend/blend_scorer.h"
#include "recommend/config.h"
#include "recommend/count_scorer.h"
#include "recommend/label.h"
#include "recommend/logistic_scorer.h"
#include "recommend/recommender.h"
#include "recommend/wording.h"
#include "temp_dir.h"

using namespace littletales::recommender;
using littletales::TempDir;

namespace {

// A small worked example. Row 7 has no label.
const std::vector<Example> kRows = {
    {{"garden", "shy", "frog"}, 1, 1},        {{"garden", "reaching", "bird"}, 1, 1},
    {{"moon", "finding", "star"}, 0, 1},      {{"moon", "shy", "rabbit"}, 0.5, 1},
    {{"garden", "sharing", "rabbit"}, 0, 1},  {{"garden", "shy", "bird"}, 1, 1}};

const std::vector<Idea> kHistory = {
    {"garden", "shy", "frog"},       {"garden", "reaching", "bird"}, {"moon", "finding", "star"},
    {"moon", "shy", "rabbit"},       {"garden", "sharing", "rabbit"}, {"garden", "shy", "bird"},
    {"moon", "reaching", "star"}};

Config guideConfig() {
    Config config;
    config.problem_kinds = {"reaching", "finding", "mending", "sharing", "shy"};
    config.friend_kinds = {"frog", "bird", "rabbit", "star"};
    config.explore_one_in = 0;
    return config;
}

const std::vector<std::string> kThemes = {"garden", "moon"};

}  // namespace

TEST(LabelTest, ARatingIsBelievedOverEverythingElse) {
    const struct { const char* rating; double liked; } cases[] = {
        {"loved", 1.0}, {"ok", 0.5}, {"no", 0.0}};
    for (const auto& c : cases) {
        const auto label = labelOf(c.rating, true, 5);
        ASSERT_TRUE(label.has_value()) << c.rating;
        EXPECT_EQ(label->liked, c.liked) << c.rating;
        EXPECT_EQ(label->weight, 1.0) << c.rating;
    }
}

TEST(LabelTest, AStarOrAReplayIsAWeakerSignOfLiking) {
    for (const auto& label : {labelOf("", true, 0), labelOf("", false, 2)}) {
        ASSERT_TRUE(label.has_value());
        EXPECT_EQ(label->liked, 1.0);
        EXPECT_EQ(label->weight, 0.5);
    }
}

TEST(LabelTest, NoSignIsUnknownAndNotDisliked) {
    EXPECT_FALSE(labelOf("", false, 0).has_value());
    EXPECT_FALSE(labelOf("", false, 1).has_value());
}

TEST(CountScorerTest, ScoresTagsAsTheGuideDoes) {
    const CountScorer scorer(kRows);
    const struct { Slot slot; const char* value; double score; } cases[] = {
        {&Idea::theme, "garden", 0.67},    {&Idea::theme, "moon", 0.38},
        {&Idea::problem, "shy", 0.70},     {&Idea::problem, "reaching", 0.67},
        {&Idea::problem, "finding", 0.33}, {&Idea::problem, "mending", 0.50},
        {&Idea::friend_kind, "bird", 0.75}, {&Idea::friend_kind, "frog", 0.67},
        {&Idea::friend_kind, "star", 0.33}};
    for (const auto& c : cases) {
        // The guide rounds to two places: moon is 0.375 there as 0.38
        EXPECT_NEAR(scorer.tag(c.slot, c.value).score, c.score, 0.0051) << c.value;
    }
    EXPECT_NEAR(scorer.score({"garden", "shy", "bird"}), 0.71, 0.005);
    EXPECT_NEAR(scorer.score({"garden", "reaching", "bird"}), 0.69, 0.005);
    EXPECT_NEAR(scorer.score({"garden", "mending", "frog"}), 0.61, 0.005);
    EXPECT_NEAR(scorer.score({"moon", "finding", "star"}), 0.35, 0.005);
}

TEST(CountScorerTest, AnEmptyTagCountsForNothingAndWeightIsRespected) {
    const CountScorer scorer({{{"garden", "", ""}, 1, 1}, {{"garden", "shy", ""}, 1, 0.5}});
    EXPECT_EQ(scorer.tag(&Idea::problem, "").weight, 0);
    EXPECT_EQ(scorer.tag(&Idea::friend_kind, "").score, 0.5);
    EXPECT_DOUBLE_EQ(scorer.tag(&Idea::theme, "garden").score, 2.5 / 3.5);
    EXPECT_DOUBLE_EQ(scorer.tag(&Idea::problem, "shy").score, 1.5 / 2.5);
}

TEST(LogisticScorerTest, LearnsWhatTheGuideDoes) {
    const LogisticScorer scorer(kRows);
    EXPECT_NEAR(scorer.bias(), -0.06, 0.01);
    EXPECT_NEAR(scorer.weight(&Idea::problem, "shy"), 1.45, 0.01);
    EXPECT_NEAR(scorer.weight(&Idea::friend_kind, "rabbit"), -1.01, 0.01);
    EXPECT_EQ(scorer.weight(&Idea::problem, "mending"), 0);
    EXPECT_NEAR(scorer.score({"garden", "shy", "bird"}), 0.96, 0.01);
    EXPECT_NEAR(scorer.score({"garden", "reaching", "bird"}), 0.92, 0.01);
    EXPECT_NEAR(scorer.score({"garden", "mending", "frog"}), 0.76, 0.01);
    EXPECT_NEAR(scorer.score({"moon", "finding", "star"}), 0.09, 0.01);
}

TEST(LogisticScorerTest, KnowsNothingWithoutRowsAndTrustsALightRowLess) {
    EXPECT_EQ(LogisticScorer({}).score({"garden", "shy", "bird"}), 0.5);
    const Idea idea{"garden", "shy", "bird"};
    const double full = LogisticScorer({{idea, 1, 1}}).score(idea);
    const double half = LogisticScorer({{idea, 1, 0.5}}).score(idea);
    EXPECT_GT(half, 0.5);
    EXPECT_LT(half, full);
}

TEST(LogisticScorerTest, TrainsOnManyRowsQuickly) {
    const Config config = guideConfig();
    std::vector<Example> rows;
    for (int i = 0; i < 500; ++i) {
        rows.push_back({{kThemes[i % 2], config.problem_kinds[i % 5], config.friend_kinds[i % 4]},
                        (i % 3) / 2.0, 1});
    }
    const auto start = std::chrono::steady_clock::now();
    const LogisticScorer scorer(rows);
    const std::chrono::duration<double, std::milli> taken =
        std::chrono::steady_clock::now() - start;
    std::cout << "Trained on 500 rows in " << taken.count() << " ms\n";
    EXPECT_LT(taken.count(), 5000);
}

TEST(BlendScorerTest, TheModelsShareGrowsWithTheExamples) {
    const Idea idea{"garden", "shy", "bird"};
    const BlendScorer none({});
    EXPECT_EQ(none.share(), 0);
    EXPECT_EQ(none.score(idea), 0.5);

    const BlendScorer few(kRows);
    EXPECT_DOUBLE_EQ(few.share(), 6.0 / 26);
    EXPECT_DOUBLE_EQ(few.score(idea), 20.0 / 26 * CountScorer(kRows).score(idea) +
                                          6.0 / 26 * LogisticScorer(kRows).score(idea));
    EXPECT_DOUBLE_EQ(BlendScorer(std::vector<Example>(20, {idea, 1, 1})).share(), 0.5);
}

TEST(RecommenderTest, ScoresWithTheScorerTheSettingsName) {
    Config config = guideConfig();
    std::mt19937 random(1);
    const struct { ScorerKind kind; double best; } cases[] = {
        {ScorerKind::Counting, CountScorer(kRows).score({"garden", "shy", "bird"})},
        {ScorerKind::Logistic, LogisticScorer(kRows).score({"garden", "shy", "bird"})},
        {ScorerKind::Blend, BlendScorer(kRows).score({"garden", "shy", "bird"})}};
    for (const auto& c : cases) {
        config.scorer = c.kind;
        const auto pick = Recommender(config).recommend(kThemes, kRows, {}, {}, random);
        ASSERT_TRUE(pick.has_value());
        EXPECT_DOUBLE_EQ(pick->score, c.best);
    }
}

TEST(ConfigTest, TheScorerIsReadAndAnUnknownOneIsReported) {
    const TempDir dir;
    const auto load = [&dir](const std::string& line) {
        std::ofstream(dir.file("r.json"))
            << "{" << line
            << R"("problem_kinds":["shy"],"friend_kinds":["frog"],"theme_friends":{},
                  "explore_one_in":4,"recent_stories":3})";
        return loadConfig(dir.file("r.json"));
    };
    EXPECT_EQ(load("").value.scorer, ScorerKind::Counting);
    EXPECT_EQ(load(R"("scorer":"counting",)").value.scorer, ScorerKind::Counting);
    EXPECT_EQ(load(R"("scorer":"logistic",)").value.scorer, ScorerKind::Logistic);
    EXPECT_EQ(load(R"("scorer":"blend",)").value.scorer, ScorerKind::Blend);
    const auto unknown = load(R"("scorer":"magic",)");
    EXPECT_FALSE(unknown.ok);
    EXPECT_NE(unknown.message.find("magic"), std::string::npos) << unknown.message;
    EXPECT_FALSE(load(R"("scorer":3,)").ok);
}

TEST(RecommenderTest, TakesTheBestAndKeepsAwayFromWhatWasLatelyHeard) {
    const Recommender recommender(guideConfig());
    std::mt19937 random(1);
    const auto first = recommender.recommend(kThemes, kRows, {}, {}, random);
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->idea.problem, "shy");
    EXPECT_EQ(first->idea.friend_kind, "bird");
    EXPECT_NEAR(first->score, 0.71, 0.005);
    EXPECT_FALSE(first->explored);

    // The last three stories used sharing, shy, reaching, rabbit, bird and star
    const auto next = recommender.recommend(kThemes, kRows, kHistory, {}, random);
    ASSERT_TRUE(next.has_value());
    EXPECT_EQ(next->idea.theme, "garden");
    EXPECT_EQ(next->idea.problem, "mending");
    EXPECT_EQ(next->idea.friend_kind, "frog");
    EXPECT_NEAR(next->score, 0.61, 0.005);
}

TEST(RecommenderTest, ATurnedDownIdeaIsNotOfferedAgain) {
    const Recommender recommender(guideConfig());
    std::mt19937 random(1);
    std::vector<Idea> turned_down;
    const std::size_t all = recommender.candidates({"garden"}).size();
    for (std::size_t i = 0; i < all; ++i) {
        const auto pick = recommender.recommend({"garden"}, kRows, {}, turned_down, random);
        ASSERT_TRUE(pick.has_value()) << i;
        turned_down.push_back(pick->idea);
    }
    EXPECT_FALSE(recommender.recommend({"garden"}, kRows, {}, turned_down, random));
}

TEST(RecommenderTest, VarietyIsDroppedWhenItWouldLeaveNothing) {
    Config config = guideConfig();
    config.problem_kinds = {"shy"};
    const Recommender recommender(config);
    EXPECT_EQ(recommender.allowed({"garden"}, kHistory).size(), 4u);
}

TEST(RecommenderTest, ExploringFollowsItsSettingAndASeedRepeats) {
    Config config = guideConfig();
    std::mt19937 random(1);
    config.explore_one_in = 1;
    for (int i = 0; i < 20; ++i) {
        EXPECT_TRUE(Recommender(config).recommend(kThemes, kRows, {}, {}, random)->explored);
    }
    config.explore_one_in = 4;
    int explored = 0;
    const Recommender often(config);
    for (int i = 0; i < 1000; ++i) {
        explored += often.recommend(kThemes, kRows, {}, {}, random)->explored;
    }
    EXPECT_GT(explored, 200);
    EXPECT_LT(explored, 300);

    std::mt19937 first(9), second(9);
    for (int i = 0; i < 20; ++i) {
        const auto a = often.recommend(kThemes, {}, {}, {}, first);
        const auto b = often.recommend(kThemes, {}, {}, {}, second);
        EXPECT_EQ(a->idea.theme + a->idea.problem + a->idea.friend_kind,
                  b->idea.theme + b->idea.problem + b->idea.friend_kind);
    }
}

TEST(RecommenderTest, FriendsSuitTheThemeAndAnOwnThemeAllowsAll) {
    Config config = guideConfig();
    config.theme_friends = {{"moon", {"star"}}};
    const Recommender recommender(config);
    EXPECT_EQ(recommender.candidates({"moon"}).size(), config.problem_kinds.size());
    EXPECT_EQ(recommender.candidates({"custom-1"}).size(),
              config.problem_kinds.size() * config.friend_kinds.size());
    std::mt19937 random(1);
    EXPECT_FALSE(recommender.recommend({}, {}, {}, {}, random));
}

TEST(WordingTest, WordsTheIdeaForTheCardAndTheWriter) {
    EXPECT_EQ(cardText({"t", "shy", "frog"}, "Magical Garden"), "Magical Garden: a shy frog");
    EXPECT_EQ(cardText({"t", "reaching", "elephant"}, "Village"),
              "Village: an elephant who wants to reach something");
    EXPECT_EQ(cardText({"t", "bored", "other"}, "Sea"), "Sea: a bored friend");
    const std::string section = ideaSection("left_out", "tortoise");
    for (const char* part : {"a tortoise", "it feels left out", "\"left_out\"", "\"tortoise\""}) {
        EXPECT_NE(section.find(part), std::string::npos) << part;
    }
    EXPECT_EQ(ideaSection("", "tortoise"), "");
    EXPECT_EQ(ideaSection("shy", ""), "");
}

TEST(ConfigTest, TheShippedSettingsLoadAndEveryProblemHasWords) {
    const auto loaded = loadConfig(std::string(PROJECT_ROOT_DIR) + "/config/recommender.json");
    ASSERT_TRUE(loaded.ok) << loaded.message;
    EXPECT_EQ(loaded.value.explore_one_in, 4);
    EXPECT_EQ(loaded.value.recent_stories, 3);
    for (const auto& kind : loaded.value.problem_kinds) {
        EXPECT_NE(ideaSection(kind, "frog"), "") << kind;
    }
}

TEST(ConfigTest, AMissingOrBrokenFileIsReported) {
    EXPECT_FALSE(loadConfig("/nowhere/recommender.json").ok);
    const TempDir dir;
    for (const char* text : {"not json", "{}",
                             R"({"problem_kinds":[],"friend_kinds":["frog"],
                                 "theme_friends":{},"explore_one_in":4,"recent_stories":3})"}) {
        std::ofstream(dir.file("r.json")) << text;
        const auto loaded = loadConfig(dir.file("r.json"));
        EXPECT_FALSE(loaded.ok) << text;
        EXPECT_NE(loaded.message, "") << text;
    }
}
