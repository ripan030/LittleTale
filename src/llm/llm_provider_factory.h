#pragma once

#include "llm_provider.h"
#include "llm/story_schemas.h"
#include <memory>
#include <string>

namespace littletales {

enum class ProviderType {
    GEMINI,
    DUMMY
};

inline constexpr const char* kPrimaryGeminiModel = "gemini-3.5-flash-lite";
inline constexpr const char* kFallbackGeminiModel = "gemini-3.1-flash-lite";

std::unique_ptr<ILLMProvider> createLLMProvider(
    ProviderType type,
    StorySchemaSet schemas,
    const std::string& api_key = "",
    const std::string& model_name = kPrimaryGeminiModel,
    const std::string& fallback_model_name = kFallbackGeminiModel);

} // namespace littletales
