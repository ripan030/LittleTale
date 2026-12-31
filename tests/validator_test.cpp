#include <gtest/gtest.h>
#include "llm/llm_provider_factory.h"
#include "validation/story_validator.h"

#include <functional>

using namespace littletales;
using json = nlohmann::json;
using E = ValidationError;

// Each test takes a valid mock reply, breaks one thing and expects a rejection.
class ValidatorTest : public ::testing::Test {
protected:
    const std::string root_ = PROJECT_ROOT_DIR;
    StorySchemaSet schemas_ = StorySchemaSet::loadFromFiles(
        root_ + "/config/stage1_gemini_schema.json",
        root_ + "/config/stage2_gemini_schema.json");
    std::unique_ptr<StoryValidator> validator_;
    json stage1_;
    json stage2_;

    void SetUp() override {
        validator_ = std::make_unique<StoryValidator>(
            schemas_.stage1_schema, schemas_.stage2_schema);

        auto llm = createLLMProvider(ProviderType::DUMMY, schemas_);
        stage1_ = json::parse(llm->generate("", GenerationStage::STAGE_1_INTRO).raw_json_text);
        stage2_ = json::parse(llm->generate("", GenerationStage::STAGE_2_CONTINUATION).raw_json_text);
    }

    void expectStage1Rejected(E error, const std::function<void(json&)>& breakIt) {
        json doc = stage1_;
        breakIt(doc);
        const auto result = validator_->validateStage1(doc.dump());
        EXPECT_FALSE(result.ok) << doc.dump();
        EXPECT_EQ(result.error, error) << result.message;
    }

    void expectStage2Rejected(E error, const std::function<void(json&)>& breakIt) {
        json doc = stage2_;
        breakIt(doc);
        const auto result = validator_->validateStage2(doc.dump());
        EXPECT_FALSE(result.ok) << doc.dump();
        EXPECT_EQ(result.error, error) << result.message;
    }
};

TEST_F(ValidatorTest, ReadsTheTagsOfThePlan) {
    const auto result = validator_->validateStage1(stage1_.dump());
    ASSERT_TRUE(result.ok) << result.message;
    EXPECT_EQ(result.value.problem_kind, "finding");
    EXPECT_EQ(result.value.friend_kind, "squirrel");
}

TEST_F(ValidatorTest, RejectsAMissingOrUnknownTag) {
    for (const char* tag : {"problem_kind", "friend_kind"}) {
        expectStage1Rejected(E::SCHEMA_VALIDATION_FAILED,
            [tag](json& d) { d["plan"].erase(tag); });
        expectStage1Rejected(E::SCHEMA_VALIDATION_FAILED,
            [tag](json& d) { d["plan"][tag] = "dragon"; });
    }
}

TEST_F(ValidatorTest, RejectsInvalidJson) {
    for (const std::string raw : {"", "not json", "{\"title\": \"cut off", "[1, 2]"}) {
        EXPECT_EQ(validator_->validateStage1(raw).error, E::INVALID_JSON) << raw;
        EXPECT_EQ(validator_->validateStage2(raw).error, E::INVALID_JSON) << raw;
    }
}

TEST_F(ValidatorTest, AcceptsReplyWrappedInCodeFences) {
    const auto result = validator_->validateStage1("```json\n" + stage1_.dump() + "\n```");
    EXPECT_TRUE(result.ok) << result.message;
}

TEST_F(ValidatorTest, RejectsMissingField) {
    expectStage1Rejected(E::SCHEMA_VALIDATION_FAILED, [](json& d) { d.erase("interaction"); });
    expectStage2Rejected(E::SCHEMA_VALIDATION_FAILED, [](json& d) { d.erase("ending"); });
}

TEST_F(ValidatorTest, RejectsExtraField) {
    expectStage1Rejected(E::SCHEMA_VALIDATION_FAILED, [](json& d) { d["extra"] = 1; });
    // Stage 2 must not introduce another choice
    expectStage2Rejected(E::SCHEMA_VALIDATION_FAILED,
        [&](json& d) { d["interaction"] = stage1_["interaction"]; });
}

TEST_F(ValidatorTest, RejectsWrongChapterCount) {
    expectStage1Rejected(E::SCHEMA_VALIDATION_FAILED, [](json& d) { d["chapters"].erase(1); });
    expectStage2Rejected(E::SCHEMA_VALIDATION_FAILED,
        [](json& d) { d["chapters"].push_back(d["chapters"][0]); });
}

TEST_F(ValidatorTest, RejectsWrongChapterNumber) {
    // In the schema's range but out of order, so only the domain check catches it
    expectStage1Rejected(E::DOMAIN_INVARIANT_FAILED,
        [](json& d) { d["chapters"][1]["chapter_number"] = 1; });
    expectStage2Rejected(E::DOMAIN_INVARIANT_FAILED,
        [](json& d) { std::swap(d["chapters"][0], d["chapters"][1]); });
}

TEST_F(ValidatorTest, RejectsAChapterInOneBlock) {
    expectStage1Rejected(E::SCHEMA_VALIDATION_FAILED,
        [](json& d) { d["chapters"][0]["paragraphs"] = {"All of it."}; });
}

TEST_F(ValidatorTest, AcceptsAnyOtherNumberOfParagraphs) {
    stage1_["chapters"][0]["paragraphs"] = {"One.", "Two."};
    EXPECT_TRUE(validator_->validateStage1(stage1_.dump()).ok);
    stage2_["chapters"][0]["paragraphs"] = {"One.\n\nTwo.", "Three.", "Four."};
    const auto result = validator_->validateStage2(stage2_.dump());
    ASSERT_TRUE(result.ok) << result.message;
    EXPECT_EQ(result.value.chapters[0].paragraphs.size(), 4u);
}

// The plan has to be written before the story that follows it
TEST_F(ValidatorTest, ThePlanIsRequiredAndComesFirst) {
    expectStage1Rejected(E::SCHEMA_VALIDATION_FAILED, [](json& d) { d.erase("plan"); });
    expectStage2Rejected(E::SCHEMA_VALIDATION_FAILED, [](json& d) { d.erase("plan"); });
    EXPECT_EQ(schemas_.stage1_schema["propertyOrdering"][0], "plan");
    EXPECT_EQ(schemas_.stage2_schema["propertyOrdering"][0], "plan");
}

TEST_F(ValidatorTest, RejectsDuplicateChoiceId) {
    expectStage1Rejected(E::DOMAIN_INVARIANT_FAILED,
        [](json& d) { d["interaction"]["choices"][1]["id"] = "A"; });
}

TEST_F(ValidatorTest, RejectsBlankText) {
    expectStage1Rejected(E::DOMAIN_INVARIANT_FAILED, [](json& d) { d["title"] = "  "; });
    expectStage1Rejected(E::DOMAIN_INVARIANT_FAILED,
        [](json& d) { d["interaction"]["choices"][0]["text"] = ""; });
    expectStage2Rejected(E::DOMAIN_INVARIANT_FAILED,
        [](json& d) { d["ending"]["description"] = "\n"; });
}
