#pragma once

#include <memory>
#include <string>
#include <nlohmann/json.hpp>

#include "common/result.h"
#include "story/story_types.h"

namespace littletales {

enum class ValidationError {
    None,
    INVALID_JSON,
    SCHEMA_VALIDATION_FAILED,
    DOMAIN_INVARIANT_FAILED
};

class IStoryValidator {
public:
    virtual ~IStoryValidator() = default;

    virtual Result<Stage1Payload, ValidationError> validateStage1(const std::string& raw_json) const = 0;
    virtual Result<Stage2Payload, ValidationError> validateStage2(const std::string& raw_json) const = 0;
};

class StoryValidator final : public IStoryValidator {
public:
    // Accepts the exact responseSchema JSON objects used by GeminiProvider.
    // Throws std::invalid_argument if either schema fails to compile.
    StoryValidator(
        const nlohmann::json& stage1_gemini_schema,
        const nlohmann::json& stage2_gemini_schema);

    ~StoryValidator() override;

    StoryValidator(const StoryValidator&) = delete;
    StoryValidator& operator=(const StoryValidator&) = delete;

    Result<Stage1Payload, ValidationError> validateStage1(const std::string& raw_json) const override;
    Result<Stage2Payload, ValidationError> validateStage2(const std::string& raw_json) const override;

    // Exposed for unit-testing Gemini-to-Draft07 schema translation
    static nlohmann::json convertGeminiSchemaToDraft07(
        const nlohmann::json& gemini_schema,
        bool forbid_additional_properties = true);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace littletales
