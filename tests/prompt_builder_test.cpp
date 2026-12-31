#include <gtest/gtest.h>
#include "config/story_config.h"
#include "prompt/prompt_builder.h"
#include <filesystem>
#include <fstream>
#include <random>
#include <string>

namespace fs = std::filesystem;
using namespace littletales;
using json = nlohmann::json;

namespace {

ThemeContext testTheme() {
    return {"forest", "Forest", "Tall trees", "Calm"};
}

}  // namespace

class PromptBuilderTest : public ::testing::Test {
protected:
    fs::path temp_root_;
    fs::path prompts_dir_;

    void SetUp() override {
        // Unique per test: CTest runs each one as its own process, possibly in parallel
        temp_root_ = fs::temp_directory_path() /
            ("littletales_pb_test_" + std::to_string(std::random_device{}()));
        prompts_dir_ = temp_root_ / "prompts";

        fs::create_directories(prompts_dir_ / "v1");

        writeFile(prompts_dir_ / "v1" / "introduction.txt",
            "Hero: {{CHILD_NAME}}, Age: {{CHILD_AGE}}, Lang: {{LANGUAGE}}\n"
            "Theme: {{THEME_NAME}} | {{THEME_SETTING}} | {{THEME_TONE}}\n"
            "Format: {{WORD_COUNT_RANGE}} words\n"
            "Rules:\n- {{SAFETY_RULES_BULLETS}}");

        writeFile(prompts_dir_ / "v1" / "continuation.txt",
            "Hero: {{CHILD_NAME}} ({{LANGUAGE}})\n"
            "Age: {{CHILD_AGE}}\n"
            "Theme: {{THEME_NAME}} | {{THEME_SETTING}} | {{THEME_TONE}}\n"
            "Title: {{STORY_TITLE}}\n"
            "Chars: {{CHARACTERS_JSON}}\n"
            "Prev:\n{{PREVIOUS_CHAPTERS_TEXT}}"
            "Choice {{SELECTED_CHOICE_ID}}: {{SELECTED_CHOICE_TEXT}}\n"
            "Outline: {{BRANCH_OUTLINE_JSON}}\n"
            "Format: {{WORD_COUNT_RANGE}} words\n"
            "Rules:\n- {{SAFETY_RULES_BULLETS}}");

    }

    void TearDown() override {
        fs::remove_all(temp_root_);
    }

    PromptBuilder makeBuilder() const {
        return PromptBuilder(prompts_dir_.string(), testRecipe());
    }

    static StoryRecipe testRecipe() {
        return {"v1", "160-190", {"No scary monsters.", "Positive ending only."}};
    }

    static void writeFile(const fs::path& path, const std::string& content) {
        std::ofstream out(path);
        out << content;
    }
};

// Initialization & Error Handling Tests
TEST_F(PromptBuilderTest, ThrowsWhenPromptFileMissing) {
    StoryRecipe recipe = testRecipe();
    recipe.recipe_version = "v99";
    EXPECT_THROW(PromptBuilder(prompts_dir_.string(), recipe), std::runtime_error);
}

TEST_F(PromptBuilderTest, ReturnsConfiguredPromptVersion) {
    EXPECT_EQ(makeBuilder().getVersion(), "v1");
}

TEST_F(PromptBuilderTest, Stage2PromptNeedsASelectedChoice) {
    EXPECT_THROW(makeBuilder().buildStage2Prompt({1, "Aarav", 6, "English"}, testTheme(), Story{}),
                 std::invalid_argument);
}

// Stage 1 Generation Tests
TEST_F(PromptBuilderTest, BuildStage1PromptReplacesAllPlaceholders) {
    const PromptBuilder builder = makeBuilder();

    ChildProfile profile{1, "Aarav", 6, "English"};
    ThemeContext theme{
        "magical_forest",
        "Magical Forest",
        "Glowing moss and talking animals",
        "Gentle and wondrous"
    };

    std::string prompt = builder.buildStage1Prompt(profile, theme);

    // Verify no unreplaced template tokens remain
    EXPECT_EQ(prompt.find("{{"), std::string::npos);
    EXPECT_EQ(prompt.find("}}"), std::string::npos);

    // Verify injected values
    EXPECT_NE(prompt.find("Hero: Aarav, Age: 6, Lang: English"), std::string::npos);
    EXPECT_NE(prompt.find("Theme: Magical Forest | Glowing moss and talking animals | Gentle and wondrous"), std::string::npos);
    EXPECT_NE(prompt.find("Format: 160-190 words"), std::string::npos);
    EXPECT_NE(prompt.find("- No scary monsters.\n- Positive ending only."), std::string::npos);
}

TEST_F(PromptBuilderTest, Stage1PromptTakesAnIdeaOrLeavesNoTrace) {
    writeFile(prompts_dir_ / "v1" / "introduction.txt", "A\n{{STORY_IDEA}}B");
    const PromptBuilder builder = makeBuilder();
    ChildProfile profile{1, "Tanaya", 5, "English"};
    EXPECT_EQ(builder.buildStage1Prompt(profile, testTheme()), "A\nB");
    EXPECT_EQ(builder.buildStage1Prompt(profile, testTheme(), {}, "IDEA\n\n"), "A\nIDEA\n\nB");
}

TEST_F(PromptBuilderTest, Stage1PromptCarriesFavourites) {
    writeFile(prompts_dir_ / "v1" / "introduction.txt",
        "Likes: {{CHILD_FAVOURITES}}");
    const PromptBuilder builder = makeBuilder();
    const ThemeContext theme = testTheme();

    ChildProfile profile{1, "Tanaya", 5, "English"};
    EXPECT_EQ(builder.buildStage1Prompt(profile, theme),
              "Likes: none given");

    profile.favourites = {"food: mango", "toy: ball"};
    EXPECT_EQ(builder.buildStage1Prompt(profile, theme),
              "Likes: food: mango; toy: ball");
}

// Stage 2 Generation Tests
TEST_F(PromptBuilderTest, BuildStage2PromptInjectsContinuityAndBranchOutline) {
    const PromptBuilder builder = makeBuilder();

    ChildProfile profile{1, "Tanaya", 5, "Hindi"};
    Story story;
    story.title = "Tanaya and the Magical Forest";
    story.characters = {{"Tanaya", "Explorer"}};
    story.chapters = {{1, "Morning", {"Chapter one text."}}, {2, "The Path", {"Chapter two text."}}};
    story.interaction = Interaction{"Which way?",
        {{"B", "Follow the musical river", {{"Meets frogs"}, "Frogs go home"}}}};
    story.selected_choice_id = "B";

    std::string prompt = builder.buildStage2Prompt(profile, testTheme(), story);

    // Verify no unreplaced template tokens remain
    EXPECT_EQ(prompt.find("{{"), std::string::npos);
    EXPECT_EQ(prompt.find("}}"), std::string::npos);

    // Verify continuity data
    EXPECT_NE(prompt.find("Hero: Tanaya (Hindi)"), std::string::npos);
    EXPECT_NE(prompt.find("Age: 5"), std::string::npos);
    EXPECT_NE(prompt.find("Theme: Forest | Tall trees | Calm"), std::string::npos);
    EXPECT_NE(prompt.find("Title: Tanaya and the Magical Forest"), std::string::npos);
    EXPECT_NE(prompt.find("Chapter 1: Morning\nChapter one text."), std::string::npos);
    EXPECT_NE(prompt.find("Chapter 2: The Path\nChapter two text."), std::string::npos);
    EXPECT_NE(prompt.find("Choice B: Follow the musical river"), std::string::npos);
    EXPECT_NE(prompt.find("Frogs go home"), std::string::npos);
}

// Edge Case: Repeated Placeholder Occurrences
TEST_F(PromptBuilderTest, ReplacesMultipleOccurrencesOfSamePlaceholder) {
    writeFile(prompts_dir_ / "v1" / "introduction.txt",
        "{{CHILD_NAME}} walked into the woods. {{CHILD_NAME}} smiled.");

    const PromptBuilder builder = makeBuilder();
    ChildProfile profile{1, "Mira", 7, "English"};
    ThemeContext theme{"forest", "Forest", "Trees", "Calm"};

    std::string prompt = builder.buildStage1Prompt(profile, theme);
    EXPECT_EQ(prompt, "Mira walked into the woods. Mira smiled.");
}

// Production Template Smoke Tests (Validates real repository files)
TEST(PromptBuilderProductionSmokeTest, RealStage1TemplateHasNoUnreplacedTokens) {
#ifndef PROJECT_ROOT_DIR
    GTEST_SKIP() << "PROJECT_ROOT_DIR not defined by build system.";
#else
    std::string prompts_dir = std::string(PROJECT_ROOT_DIR) + "/prompts";
    StoryConfig config(std::string(PROJECT_ROOT_DIR) + "/config");
    ASSERT_TRUE(config.load().ok);

    const PromptBuilder builder(prompts_dir, config.getStoryRecipe());

    ChildProfile profile{1, "Aarav", 6, "English"};
    ThemeContext theme{
        "magical_forest",
        "Magical Forest",
        "Sunlit trees and friendly talking animals",
        "Gentle and wondrous"
    };

    std::string rendered = builder.buildStage1Prompt(profile, theme);

    EXPECT_FALSE(rendered.empty());
    EXPECT_EQ(rendered.find("{{"), std::string::npos)
        << "Found unreplaced opening placeholder in real introduction.txt:\n" << rendered;
    EXPECT_EQ(rendered.find("}}"), std::string::npos)
        << "Found unreplaced closing placeholder in real introduction.txt:\n" << rendered;
#endif
}

TEST(PromptBuilderProductionSmokeTest, RealStage2TemplateHasNoUnreplacedTokens) {
#ifndef PROJECT_ROOT_DIR
    GTEST_SKIP() << "PROJECT_ROOT_DIR not defined by build system.";
#else
    std::string prompts_dir = std::string(PROJECT_ROOT_DIR) + "/prompts";
    StoryConfig config(std::string(PROJECT_ROOT_DIR) + "/config");
    ASSERT_TRUE(config.load().ok);

    const PromptBuilder builder(prompts_dir, config.getStoryRecipe());

    ChildProfile profile{1, "Aarav", 6, "English"};
    Story story;
    story.title = "Aarav and the Glowing Moss";
    story.characters = {{"Aarav", "Curious explorer"}};
    story.chapters = {{1, "The Forest Gate", {"Chapter 1 story."}}, {2, "Two Paths", {"Chapter 2 story."}}};
    story.interaction = Interaction{"Which way?",
        {{"A", "Follow the glowing butterflies", {{"Follows butterflies"}, "Finds garden"}}}};
    story.selected_choice_id = "A";

    std::string rendered = builder.buildStage2Prompt(profile, testTheme(), story);

    EXPECT_FALSE(rendered.empty());
    EXPECT_EQ(rendered.find("{{"), std::string::npos)
        << "Found unreplaced opening placeholder in real continuation.txt:\n" << rendered;
    EXPECT_EQ(rendered.find("}}"), std::string::npos)
        << "Found unreplaced closing placeholder in real continuation.txt:\n" << rendered;
#endif
}

namespace {

const char* kSampleStage1Json = R"({
  "title": "Aarav and the Glowing Acorn",
  "characters": [
    {
      "name": "Aarav",
      "description": "A kind and curious six-year-old boy who loves magical bedtime adventures."
    },
    {
      "name": "Pip",
      "description": "A fluffy, soft-spoken little squirrel with a golden tail who loves to help his friends."
    }
  ],
  "chapters": [
    {
      "chapter_number": 1,
      "title": "The Whispering Trees",
      "content": "Aarav stood at the very edge of the Whispering Woods. The sun was setting, painting the sky in soft shades of pink and lavender. It was time for dreams to begin, but Aarav had one more exciting wish. He wanted to say good evening to the friendly forest animals before going to sleep.\n\nWith a gentle smile, Aarav took his first soft step onto the mossy path. The leaves above him rustled a sweet lullaby. Suddenly, a little brown ball of fluff hopped down from an oak branch. It was Pip, the squirrel with a golden tail. Pip blinked his big, sleepy eyes and gave a cheerful little twitch of his nose.\n\nHello, Aarav, whispered Pip in a voice as quiet as falling snow. We have been waiting just for you. Come with me down this cozy trail. There is something very special waiting to be found before the moon climbs high into the night sky. Aarav felt so safe and happy. He held out his hand, and together they walked deeper into the warm, glowing woods."
    },
    {
      "chapter_number": 2,
      "title": "The Fork in the Path",
      "content": "Aarav and Pip walked happily under a canopy of twinkling fireflies. The air smelled sweet like honey and fresh pine needles. Every tree seemed to hum a gentle, soothing song. After a short walk, the single path divided into two wonderful directions. The forest whispered softly, encouraging them to choose their path for the evening.\n\nTo the left, a path made of silver stones wound gently toward the whispering river. Soft blue light danced over the water, where sleepy little fish blew friendly bubble greetings. Sweet lullaby music drifted from the riverbank, promising a calm and peaceful rest by the flowing water.\n\nTo the right, a path of soft velvet moss climbed up toward the giant sleeping tree. Glowing lanterns hung from its low branches, and a cluster of fluffy cloud pillows rested underneath. It looked like the coziest place in the whole world to rest and look at the stars. Aarav looked at Pip, wondering which magical adventure they should try next."
    }
  ],
  "interaction": {
    "question": "Which magical path should Aarav and Pip explore next?",
    "choices": [
      {
        "id": "A",
        "text": "Follow the silver stone path to the whispering river.",
        "branch_outline": {
          "events": [
            "Aarav and Pip skip down the silver stones toward the glowing river.",
            "They meet a friendly singing frog who teaches them a water lullaby.",
            "They float on a giant lily pad boat under the starlit sky."
          ],
          "ending_direction": "A peaceful rest by the gentle river, listening to the water sing them to sleep."
        }
      },
      {
        "id": "B",
        "text": "Follow the mossy path to the giant sleeping tree.",
        "branch_outline": {
          "events": [
            "Aarav and Pip climb the soft mossy hill to the giant sleeping tree.",
            "They meet a wise old owl who shares sweet dreams in a glowing teacup.",
            "They curl up on the giant cloud pillows to watch the stars twinkle."
          ],
          "ending_direction": "A cozy, cloud-soft slumber high up in the branches of the great friendly tree."
        }
      }
    ]
  },
  "story_summary": "Six-year-old Aarav enters the magical Whispering Woods at sunset with his friend Pip the squirrel. After a pleasant walk, they reach a fork in the path leading to a glowing river or a giant sleeping tree.",
  "story_state": {
    "location": "The fork in the path inside the Whispering Woods",
    "characters_present": [
      "Aarav",
      "Pip"
    ],
    "important_events": [
      "Aarav entered the magical forest at sunset.",
      "Aarav met Pip the squirrel.",
      "Aarav and Pip arrived at the fork in the path with two magical options."
    ]
  }
})";

Story buildStoryForChoice(const json& stage1, size_t choice_index) {
    Story story;
    story.title = stage1["title"].get<std::string>();
    for (const auto& c : stage1["characters"]) {
        story.characters.push_back({c["name"], c["description"]});
    }
    for (const auto& ch : stage1["chapters"]) {
        story.chapters.push_back({ch["chapter_number"], ch["title"], {ch["content"]}});
    }
    story.interaction = Interaction{};
    for (const auto& c : stage1["interaction"]["choices"]) {
        const auto& outline = c["branch_outline"];
        story.interaction->choices.push_back(
            {c["id"], c["text"], {outline["events"], outline["ending_direction"]}});
    }
    story.selected_choice_id = story.interaction->choices.at(choice_index).choice_id;
    return story;
}

} // namespace

TEST_F(PromptBuilderTest, Stage2PromptChoiceA_InjectsRiverBranchAndExcludesTreeBranch) {
    const PromptBuilder builder = makeBuilder();
    ChildProfile profile{1, "Aarav", 6, "English"};

    json stage1 = json::parse(kSampleStage1Json);
    const Story story = buildStoryForChoice(stage1, 0); // Choice A

    std::string prompt = builder.buildStage2Prompt(profile, testTheme(), story);

    // 1. Verify all placeholders were substituted
    EXPECT_EQ(prompt.find("{{"), std::string::npos);
    EXPECT_EQ(prompt.find("}}"), std::string::npos);

    // 2. Verify story metadata and previous chapters
    EXPECT_NE(prompt.find("Aarav and the Glowing Acorn"), std::string::npos);
    EXPECT_NE(prompt.find("Chapter 1: The Whispering Trees"), std::string::npos);
    EXPECT_NE(prompt.find("Chapter 2: The Fork in the Path"), std::string::npos);

    // 3. Verify Choice A details and branch outline are present
    EXPECT_NE(prompt.find("Choice A: Follow the silver stone path to the whispering river."), std::string::npos);
    EXPECT_NE(prompt.find("friendly singing frog"), std::string::npos);
    EXPECT_NE(prompt.find("giant lily pad boat"), std::string::npos);

    // 4. Verify unselected Choice B outline does NOT leak into the prompt
    EXPECT_EQ(prompt.find("wise old owl"), std::string::npos);
    EXPECT_EQ(prompt.find("glowing teacup"), std::string::npos);
}

TEST_F(PromptBuilderTest, Stage2PromptChoiceB_InjectsTreeBranchAndExcludesRiverBranch) {
    const PromptBuilder builder = makeBuilder();
    ChildProfile profile{1, "Aarav", 6, "English"};

    json stage1 = json::parse(kSampleStage1Json);
    const Story story = buildStoryForChoice(stage1, 1); // Choice B

    std::string prompt = builder.buildStage2Prompt(profile, testTheme(), story);

    // 1. Verify all placeholders were substituted
    EXPECT_EQ(prompt.find("{{"), std::string::npos);
    EXPECT_EQ(prompt.find("}}"), std::string::npos);

    // 2. Verify Choice B details and branch outline are present
    EXPECT_NE(prompt.find("Choice B: Follow the mossy path to the giant sleeping tree."), std::string::npos);
    EXPECT_NE(prompt.find("wise old owl"), std::string::npos);
    EXPECT_NE(prompt.find("giant cloud pillows"), std::string::npos);

    // 3. Verify unselected Choice A outline does NOT leak into the prompt
    EXPECT_EQ(prompt.find("friendly singing frog"), std::string::npos);
    EXPECT_EQ(prompt.find("giant lily pad boat"), std::string::npos);
}

TEST(PromptBuilderShippedTest, TheCurrentPromptsFillEveryPlaceholderAndGiveThePronoun) {
    const std::string root = PROJECT_ROOT_DIR;
    StoryConfig config(root + "/config");
    ASSERT_TRUE(config.load().ok);
    const PromptBuilder builder(root + "/prompts", config.getStoryRecipe());

    ChildProfile child;
    child.name = "Arjun";
    child.age = 5;
    child.pronoun = "he";
    const std::string prompt = builder.buildStage1Prompt(child, testTheme());
    EXPECT_NE(prompt.find("Pronoun: he"), std::string::npos);
    EXPECT_EQ(prompt.find("{{"), std::string::npos);
    EXPECT_EQ(prompt.find("She looked"), std::string::npos);
    EXPECT_NE(prompt.find("HEARD:\n- None yet\n"), std::string::npos);
    EXPECT_NE(builder.buildStage1Prompt(child, testTheme(), {"A lost kite.", "A wet nest."})
                  .find("HEARD:\n- A lost kite.\n- A wet nest.\n"), std::string::npos);
}
