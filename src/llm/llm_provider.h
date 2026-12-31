#pragma once

#include <string>
#include <cstdint>
#include <utility>
#include <vector>

#include "model_usage.h"
#include "request_control.h"

namespace littletales {

enum class GenerationStage {
    STAGE_1_INTRO,
    STAGE_2_CONTINUATION
};

// Why a generate() call failed; decides whether to retry or try another model.
enum class LLMErrorKind {
    None,
    Transient,         // Temporary server or network error, garbled reply
    Offline,           // The service could not be reached
    TooSlow,           // No reply in time
    RateLimited,       // Too many requests, or the quota is used up
    KeyRejected,       // The API key was not accepted
    ModelUnavailable,  // This model doesn't exist or has been shut down
    Fatal,             // Bad request: no model will do better
    Blocked,           // Safety filter: never retried on another model
    Cancelled          // The caller gave up
};

struct LLMResponse {
    bool success = false;
    std::string raw_json_text;
    std::string error_message;
    LLMErrorKind error_kind = LLMErrorKind::None;

    // Telemetry metrics (HLD Section 9.3)
    // One entry for each reply that counted its tokens, failed ones included
    std::vector<ModelUsage> usage;
    int64_t latency_ms = 0;
    std::string model_name;
};

// Worth another try, on this model or the next
inline bool isRetryable(LLMErrorKind kind) {
    return kind == LLMErrorKind::Transient || kind == LLMErrorKind::Offline ||
           kind == LLMErrorKind::TooSlow || kind == LLMErrorKind::RateLimited;
}

class ILLMProvider {
public:
    virtual ~ILLMProvider() = default;

    // Returns soon with Cancelled once `control` is cancelled, and with TooSlow
    // if its time runs out.
    virtual LLMResponse generate(
        const std::string& prompt,
        GenerationStage stage,
        const RequestControl& control = {}) = 0;

    virtual std::string modelName() const = 0;
};

inline LLMResponse cancelledResponse(std::string model_name) {
    LLMResponse response;
    response.error_kind = LLMErrorKind::Cancelled;
    response.error_message = "Cancelled.";
    response.model_name = std::move(model_name);
    return response;
}

inline LLMResponse tooSlowResponse(std::string model_name) {
    LLMResponse response;
    response.error_kind = LLMErrorKind::TooSlow;
    response.error_message = "Out of time.";
    response.model_name = std::move(model_name);
    return response;
}

} // namespace littletales
