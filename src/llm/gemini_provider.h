#pragma once

#include "llm_provider.h"
#include "llm/http_post.h"
#include "llm/story_schemas.h"
#include <nlohmann/json.hpp>
#include <string>

namespace littletales {

class GeminiProvider : public ILLMProvider {
public:
    GeminiProvider(
        std::string api_key,
        std::string model_name,
        StorySchemaSet schemas,
        std::string base_url = kGeminiApiUrl);

    std::string modelName() const override { return model_name_; }

    // Fills `response` from the body of an HTTP 200 reply.
    static void parseResponseBody(const std::string& body, LLMResponse& response);

    LLMResponse generate(
        const std::string& prompt,
        GenerationStage stage,
        const RequestControl& control = {}) override;

private:
    std::string api_key_;
    std::string model_name_;
    StorySchemaSet schemas_;
    std::string base_url_;

    nlohmann::json buildRequestPayload(
        const std::string& prompt,
        GenerationStage stage) const;
};

} // namespace littletales
