#include <gtest/gtest.h>
#include "llm/llm_provider_factory.h"
#include "prompt/prompt_builder.h"
#include "config/story_config.h"
#include "validation/story_validator.h"

#include <string>

using namespace littletales;

// Runs the mock provider's responses through the validator, using the real
// schemas and recipe, so the two cannot drift apart unnoticed.
class MockFlowTest : public ::testing::Test {
protected:
    const std::string root_ = PROJECT_ROOT_DIR;
    StorySchemaSet schemas_ = StorySchemaSet::loadFromFiles(
        root_ + "/config/stage1_gemini_schema.json",
        root_ + "/config/stage2_gemini_schema.json");
    std::unique_ptr<ILLMProvider> llm_ =
        createLLMProvider(ProviderType::DUMMY, schemas_);

    StoryRecipe recipe() {
        StoryConfig config(root_ + "/config");
        EXPECT_TRUE(config.load().ok);
        return config.getStoryRecipe();
    }
};

TEST_F(MockFlowTest, Stage1PassesValidation) {
    StoryValidator validator(schemas_.stage1_schema, schemas_.stage2_schema);
    const auto response = llm_->generate("", GenerationStage::STAGE_1_INTRO);
    const auto result = validator.validateStage1(response.raw_json_text);
    EXPECT_TRUE(result.ok) << result.message;
}

TEST_F(MockFlowTest, BothBranchesPassValidation) {
    StoryValidator validator(schemas_.stage1_schema, schemas_.stage2_schema);
    for (const std::string prompt : {"Choice A:", "Choice B:"}) {
        const auto response = llm_->generate(prompt, GenerationStage::STAGE_2_CONTINUATION);
        const auto result = validator.validateStage2(response.raw_json_text);
        EXPECT_TRUE(result.ok) << prompt << " " << result.message;
    }
}

// The mock picks its branch from the prompt's wording, so build the prompt from
// the shipped template rather than a hand-written string.
TEST_F(MockFlowTest, RealStage2PromptSelectsTheChosenBranch) {
    const PromptBuilder builder(root_ + "/prompts", recipe());
    const ChildProfile profile{1, "Aarav", 6, "English"};

    for (const auto& [choice, title] : {std::pair<std::string, std::string>{"A", "The Singing Frog"},
                                        {"B", "The Wise Owl's Teacup"}}) {
        Story story;
        story.interaction = Interaction{"Which way?", {{choice, "text", {}}}};
        story.selected_choice_id = choice;

        const auto response = llm_->generate(
            builder.buildStage2Prompt(profile, {"forest", "Forest", "Trees", "Calm"}, story), GenerationStage::STAGE_2_CONTINUATION);
        EXPECT_NE(response.raw_json_text.find(title), std::string::npos) << "choice " << choice;
    }
}
