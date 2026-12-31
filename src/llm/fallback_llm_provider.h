#pragma once

#include "llm_provider.h"
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace littletales {

struct RetryPolicy {
    int attempts_per_model = 2;
    std::chrono::milliseconds base_delay{1000};  // Plus up to half as much jitter
};

// Tries each provider in order, retrying failures worth retrying. Every
// generate() call starts again from the first (primary) provider.
class FallbackLLMProvider : public ILLMProvider {
public:
    using Sleeper = std::function<void(std::chrono::milliseconds)>;

    // Throws std::invalid_argument if there are no providers or no attempts.
    explicit FallbackLLMProvider(
        std::vector<std::unique_ptr<ILLMProvider>> providers,
        RetryPolicy policy = {},
        Sleeper sleeper = {});

    LLMResponse generate(
        const std::string& prompt,
        GenerationStage stage,
        const RequestControl& control = {}) override;

    // The primary model. LLMResponse::model_name holds the one that answered.
    std::string modelName() const override { return providers_.front()->modelName(); }

private:
    std::vector<std::unique_ptr<ILLMProvider>> providers_;
    RetryPolicy policy_;
    Sleeper sleeper_;
};

} // namespace littletales
