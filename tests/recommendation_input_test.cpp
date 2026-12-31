#include <gtest/gtest.h>
#include "story/recommendation_input.h"

using namespace littletales;

TEST(RecommendationInputTest, LearnsFromWhatWasWrittenAndRemembersWhatWasAskedFor) {
    StoryFeatures written;
    written.theme = "forest";
    written.problem_kind = "finding";
    written.friend_kind = "bird";
    written.suggested_problem = "shy";
    written.suggested_friend = "frog";
    written.rating = "ok";
    StoryFeatures unwritten;
    unwritten.theme = "moon";
    unwritten.suggested_problem = "bored";
    unwritten.suggested_friend = "star";

    const auto history = historyOf({written, unwritten});
    ASSERT_EQ(history.size(), 2u);
    EXPECT_EQ(history[0].problem, "finding");
    EXPECT_EQ(history[0].friend_kind, "bird");
    EXPECT_EQ(history[1].problem, "bored");
    EXPECT_EQ(history[1].friend_kind, "star");

    const auto examples = examplesOf({written, unwritten});
    ASSERT_EQ(examples.size(), 1u);
    EXPECT_EQ(examples[0].idea.problem, "finding");
    EXPECT_EQ(examples[0].liked, 0.5);
    EXPECT_EQ(examples[0].weight, 1.0);
}
