#include "llm_provider_factory.h"
#include "dummy_llm_provider.h"
#include "fallback_llm_provider.h"
#include "gemini_provider.h"
#include <stdexcept>

namespace littletales {

std::unique_ptr<ILLMProvider> createLLMProvider(
    ProviderType type,
    StorySchemaSet schemas,
    const std::string& api_key,
    const std::string& model_name,
    const std::string& fallback_model_name) {
    switch (type) {
        case ProviderType::DUMMY:
            return std::make_unique<DummyLLMProvider>();
        case ProviderType::GEMINI: {
            if (api_key.empty()) {
                throw std::invalid_argument("API key is required for GeminiProvider.");
            }
            std::vector<std::unique_ptr<ILLMProvider>> providers;
            providers.push_back(std::make_unique<GeminiProvider>(api_key, model_name, schemas));
            providers.push_back(std::make_unique<GeminiProvider>(api_key, fallback_model_name, schemas));
            return std::make_unique<FallbackLLMProvider>(std::move(providers));
        }
        default:
            throw std::invalid_argument("Unsupported LLM ProviderType.");
    }
}

} // namespace littletales
