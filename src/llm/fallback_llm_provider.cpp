#include "fallback_llm_provider.h"

#include <random>
#include <stdexcept>

namespace littletales {

FallbackLLMProvider::FallbackLLMProvider(
    std::vector<std::unique_ptr<ILLMProvider>> providers,
    RetryPolicy policy,
    Sleeper sleeper)
    : providers_(std::move(providers)), policy_(policy), sleeper_(std::move(sleeper)) {
    if (providers_.empty() || policy_.attempts_per_model < 1) {
        throw std::invalid_argument("FallbackLLMProvider needs a provider and at least one attempt.");
    }
}

LLMResponse FallbackLLMProvider::generate(const std::string& prompt, GenerationStage stage,
                                          const RequestControl& control) {
    std::minstd_rand rng{std::random_device{}()};
    std::uniform_int_distribution<long long> jitter(0, policy_.base_delay.count() / 2);

    LLMResponse response;
    std::string failures;
    // Every attempt's, so that whichever reply is returned carries them all
    std::vector<ModelUsage> spent;
    const auto finish = [&spent](LLMResponse result) {
        result.usage = spent;
        return result;
    };

    for (const auto& provider : providers_) {
        for (int attempt = 1; attempt <= policy_.attempts_per_model; ++attempt) {
            if (control.cancelled()) {
                return finish(cancelledResponse(provider->modelName()));
            }
            if (control.expired()) {
                // The last failure says more than "out of time", if there is one
                if (failures.empty()) return finish(tooSlowResponse(provider->modelName()));
                response.error_message = "Out of time:" + failures;
                return finish(response);
            }
            response = provider->generate(prompt, stage, control);
            spent.insert(spent.end(), response.usage.begin(), response.usage.end());
            if (response.success) {
                return finish(response);
            }

            const bool transient = isRetryable(response.error_kind);
            if (!transient && response.error_kind != LLMErrorKind::ModelUnavailable) {
                return finish(response);  // Blocked, a rejected key, fatal or unclassified
            }

            failures += "\n  " + provider->modelName() + " (attempt " +
                        std::to_string(attempt) + "): " + response.error_message;

            if (!transient) {
                break;  // Retrying a missing model is pointless
            }
            if (attempt < policy_.attempts_per_model) {
                // Delay doubles with each further attempt
                const auto delay = policy_.base_delay * (1 << (attempt - 1)) +
                                   std::chrono::milliseconds(jitter(rng));
                if (sleeper_) sleeper_(delay);
                else control.waitFor(delay);
            }
        }
    }

    response.error_message = "All models failed:" + failures;
    return finish(response);
}

} // namespace littletales
