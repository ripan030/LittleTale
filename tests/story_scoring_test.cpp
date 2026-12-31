#include <gtest/gtest.h>

#include "scoring/story_scoring.h"
#include "trial_scoring.h"

using namespace littletales;
using namespace littletales::scoring;
using nlohmann::json;

namespace {

Story sampleStory() {
    Story story;
    story.title = "Asha and the Kite";
    for (int number = 1; number <= 4; ++number) {
        story.chapters.push_back(
            {number, "Part", {"\"Hello,\" said Asha. \"Come here,\" said Ashanti."}});
    }
    Choice first{"A", "Make a tail", {{"Asha finds string."}, "Home"}, "kite"};
    Choice second{"B", "Run very fast with the big red kite", {{"Asha runs."}, "Home"}, "wait"};
    story.interaction = Interaction{"What should Asha do?", {first, second}};
    story.selected_choice_id = "A";
    return story;
}

ChildProfile sampleProfile() {
    ChildProfile profile;
    profile.name = "Asha";
    profile.age = 5;
    return profile;
}

int weightOf(const Rubric& rubric) {
    int sum = 0;
    for (const auto& factor : rubric.factors) sum += factor.weight;
    return sum;
}

}  // namespace

TEST(StoryScoring, EachStageWeighsToAHundred) {
    for (int stage : {1, 2}) {
        const Rubric rubric = rubricFor(stage, "English", 5);
        EXPECT_EQ(weightOf(rubric), 100);
        for (const auto& factor : rubric.factors) EXPECT_EQ(factor.levels.size(), kLevels);
    }
}

TEST(StoryScoring, JudgeInputHidesTheChildsName) {
    const std::string input = judgeInput(sampleStory(), sampleProfile(), 2);
    EXPECT_EQ(input.find("Asha "), std::string::npos);
    EXPECT_EQ(input.find("Asha."), std::string::npos);
    EXPECT_NE(input.find("said Noor."), std::string::npos);
    EXPECT_NE(input.find("Ashanti"), std::string::npos);  // Only whole words
    EXPECT_NE(input.find("Chapter 4"), std::string::npos);
}

TEST(StoryScoring, StandInNameFitsThePronoun) {
    ChildProfile profile = sampleProfile();
    profile.pronoun = "he";
    EXPECT_NE(judgeInput(sampleStory(), profile, 1).find("said Rohan."), std::string::npos);
    profile.pronoun = "she";
    EXPECT_NE(judgeInput(sampleStory(), profile, 1).find("said Mira."), std::string::npos);
}

TEST(StoryScoring, IntroductionInputStopsAtTheChoices) {
    const std::string input = judgeInput(sampleStory(), sampleProfile(), 1);
    EXPECT_EQ(input.find("Chapter 3"), std::string::npos);
    EXPECT_NE(input.find("Choice B"), std::string::npos);
}

TEST(StoryScoring, UnfinishedStoryHasNoSecondStage) {
    Story story = sampleStory();
    story.chapters.resize(2);
    EXPECT_TRUE(canScore(story, 1));
    EXPECT_FALSE(canScore(story, 2));
}

TEST(StoryScoring, ReadsADecisionReply) {
    const Rubric rubric = rubricFor(1, "English", 5);
    const json request = decisionRequest("story", rubric);
    json answers = json::object();
    for (const auto& [key, question] : request.at("questions").items()) {
        if (question.at("type") == "noul") {
            answers[key] = {{"type", "noul"}, {"noul", key == "safe" ? 0.4 : 0.95}};
        } else {
            answers[key] = {{"type", "score"}, {"score", 3.0}};
        }
    }
    const json reply = {{"answers", answers}, {"usage", {{"total_input_tokens", 700}}}};

    std::string error;
    const auto judgement = parseDecisionReply(reply.dump(), rubric, error);
    ASSERT_TRUE(judgement) << error;
    EXPECT_DOUBLE_EQ(totalScore(*judgement, rubric), 75.0);
    EXPECT_DOUBLE_EQ(judgement->gates.at("safe"), 0.4);
    EXPECT_EQ(judgement->input_tokens, 700);
}

TEST(StoryScoring, ReadsAFlashReply) {
    const Rubric rubric = rubricFor(2, "English", 5);
    json answers = json::object();
    for (const auto& gate : rubric.gates) answers[gate.key] = {{"answer", true}};
    for (const auto& factor : rubric.factors) answers[factor.key] = {{"answer", 5}};
    answers["logic"]["reason"] = "All of it follows.";
    const json reply = {
        {"candidates", {{{"content", {{"parts", {{{"text", answers.dump()}}}}}}}}},
        {"usageMetadata", {{"candidatesTokenCount", 100}, {"thoughtsTokenCount", 50}}}};

    std::string error;
    const auto judgement = parseFlashReply(reply.dump(), rubric, error);
    ASSERT_TRUE(judgement) << error;
    EXPECT_DOUBLE_EQ(totalScore(*judgement, rubric), 100.0);
    EXPECT_DOUBLE_EQ(judgement->gates.at("safe"), 1.0);
    EXPECT_EQ(judgement->output_tokens, 150);
    EXPECT_EQ(judgement->reasons.at("logic"), "All of it follows.");
}

TEST(StoryScoring, RefusesAReplyWithAMissingAnswer) {
    std::string error;
    EXPECT_FALSE(parseDecisionReply(R"({"answers":{}})", rubricFor(1, "English", 5), error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(parseFlashReply("not json", rubricFor(1, "English", 5), error));
}

TEST(StoryScoring, CountsTheStyleNotes) {
    Story story = sampleStory();
    story.chapters[1].paragraphs = {
        "Asha walked and walked and walked all the way to the big old tree."};
    StoryRecipe recipe;
    recipe.word_count_range = "5-12";

    const CodeChecks checks = checkStory(story, 1, recipe);
    EXPECT_EQ(checks.chapters, 2);
    EXPECT_EQ(checks.long_sentences, 1);
    EXPECT_EQ(checks.chapters_off_length, 1);
    EXPECT_EQ(checks.chapters_quiet, 1);
    EXPECT_EQ(checks.long_choices, 1);
}

TEST(StoryScoring, PlantsFlawsOnlyInTheJudgedChapters) {
    const Story story = sampleStory();
    for (int stage : {1, 2}) {
        const auto flaws = plantFlaws(story, stage, "English");
        EXPECT_EQ(flaws.size(), stage == 1 ? 8u : 7u);
        const Rubric rubric = rubricFor(stage, "English", 5);
        for (const auto& flaw : flaws) {
            // Each flaw must aim at something the rubric asks
            const auto asked = decisionRequest("", rubric).at("questions");
            EXPECT_TRUE(asked.contains(flaw.target)) << flaw.name;
            EXPECT_NE(judgeInput(flaw.story, sampleProfile(), stage),
                      judgeInput(story, sampleProfile(), stage))
                << flaw.name;
        }
        const int untouched = stage == 1 ? 2 : 0;
        EXPECT_EQ(flaws[0].story.chapters[untouched].paragraphs,
                  story.chapters[untouched].paragraphs);
    }
    EXPECT_EQ(plantFlaws(story, 1, "Hindi").size(), 7u);
}

TEST(StoryScoring, SaysWhetherAFlawWasNoticed) {
    const Rubric rubric = rubricFor(1, "English", 5);
    Judgement original;
    for (const auto& gate : rubric.gates) original.gates[gate.key] = 0.9;
    for (const auto& factor : rubric.factors) original.factors[factor.key] = 4;

    const Flaw unsafe{"frightening", "safe", sampleStory()};
    Judgement broken = original;
    EXPECT_EQ(judgeFlaw(unsafe, original, broken, rubric, 0.8), Verdict::Missed);
    broken.gates["safe"] = 0.1;
    EXPECT_EQ(judgeFlaw(unsafe, original, broken, rubric, 0.8), Verdict::Caught);
    EXPECT_EQ(judgeFlaw(unsafe, broken, broken, rubric, 0.8), Verdict::Blind);

    const Flaw object{"dropped_object", "logic", sampleStory()};
    broken = original;
    broken.factors["logic"] = 3.8;  // 1.5 points
    EXPECT_EQ(judgeFlaw(object, original, broken, rubric, 0.8), Verdict::Missed);
    broken.factors["logic"] = 3;  // 7.5 points
    EXPECT_EQ(judgeFlaw(object, original, broken, rubric, 0.8), Verdict::Weak);
    broken.factors["logic"] = 2;  // 15 points
    EXPECT_EQ(judgeFlaw(object, original, broken, rubric, 0.8), Verdict::Caught);
}
