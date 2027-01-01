#include <gtest/gtest.h>

#include "narration/sentences.h"

namespace littletales::narration {
namespace {

using Parts = std::vector<std::string>;

TEST(SentencesTest, SplitsAtFullStopsQuestionsAndExclamations) {
    EXPECT_EQ(sentences("The star shone. Did it sing? Yes! Then it slept\u2026 Soon."),
              (Parts{"The star shone.", "Did it sing?", "Yes!", "Then it slept\u2026", "Soon."}));
    EXPECT_EQ(sentences("\u0924\u093E\u0930\u093E \u091A\u092E\u0915\u093E\u0964 \u0935\u0939 \u0938\u094B\u092F\u093E\u0964").size(), 2u);
}

TEST(SentencesTest, KeepsAQuoteWithTheSmallLettersAfterIt) {
    EXPECT_EQ(sentences("\u201CWill you stay?\u201D asked Twinkle. \u201CYes.\u201D He sat."),
              (Parts{"\u201CWill you stay?\u201D asked Twinkle.", "\u201CYes.\u201D", "He sat."}));
    EXPECT_EQ(sentences("\"Stop!\" he said. 'Why?' she asked. It rained."),
              (Parts{"\"Stop!\" he said.", "'Why?' she asked.", "It rained."}));
}

TEST(SentencesTest, TitlesNumbersAndPunctuationDoNotEndOne) {
    EXPECT_EQ(sentences("Mr. Bear met Mrs. Owl and Dr. Fox."),
              Parts{"Mr. Bear met Mrs. Owl and Dr. Fox."});
    EXPECT_EQ(sentences("It was 3.5 steps away."), Parts{"It was 3.5 steps away."});
    EXPECT_EQ(sentences("Wow! !! It flew."), (Parts{"Wow! !!", "It flew."}));
}

TEST(SentencesTest, JoinedTheyGiveBackTheTidiedText) {
    const std::string text = "  One.\n\nTwo   three?  \"Four,\" five.  ";
    EXPECT_EQ(tidied(text), "One. Two three? \"Four,\" five.");
    std::string joined;
    for (const auto& part : sentences(text)) joined += (joined.empty() ? "" : " ") + part;
    EXPECT_EQ(joined, tidied(text));
    EXPECT_TRUE(sentences("").empty());
    EXPECT_TRUE(sentences("   ").empty());
    EXPECT_EQ(sentences("No end"), Parts{"No end"});
}

}  // namespace
}  // namespace littletales::narration
