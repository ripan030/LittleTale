#pragma once

#include <optional>

#include "llm/model_usage.h"

// What a token costs. Only tokens are saved, so a change here also changes the
// cost shown for old stories.
namespace littletales::pricing {

struct ModelPrice {
    const char* model;
    // US dollars per million tokens
    double input;
    double cached_input;
    double output;  // Thinking included
};

// Google's paid-tier standard prices, as of this day:
// https://ai.google.dev/gemini-api/docs/pricing
inline constexpr const char* kPricesDate = "29 December 2026";
inline constexpr ModelPrice kPrices[] = {
    {"gemini-3.5-flash-lite", 0.30, 0.03, 2.50},
    {"gemini-3.1-flash-lite", 0.25, 0.025, 1.50},
    {"gemini-decision-2", 0.10, 0.10, 0.00},
};

// In US dollars; empty for a model that is not in the table
inline std::optional<double> estimateCost(const ModelUsage& usage) {
    for (const auto& price : kPrices) {
        if (usage.model != price.model) continue;
        return ((usage.input_tokens - usage.cached_tokens) * price.input +
                usage.cached_tokens * price.cached_input +
                (usage.output_tokens + usage.thought_tokens) * price.output) /
               1e6;
    }
    return std::nullopt;
}

}  // namespace littletales::pricing
