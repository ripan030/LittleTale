#pragma once

#include <chrono>
#include <string>

#include <curl/curl.h>

#include "llm/llm_provider.h"
#include "llm/request_control.h"

namespace littletales {

inline constexpr const char* kGeminiApiUrl = "https://generativelanguage.googleapis.com/v1beta/";

struct HttpReply {
    long status = 0;
    std::string body;
    LLMErrorKind error = LLMErrorKind::None;
    std::string message;  // Why it failed, with the start of the body; never holds the key
    long latency_ms = 0;
};

// `body` is the reply's, which tells a bad key from a bad request
LLMErrorKind classifyHttpStatus(long status, const std::string& body = {});
LLMErrorKind classifyNetworkError(CURLcode code);

// POSTs JSON to the Gemini API, giving up after `timeout` or when `control` says
HttpReply postJson(const std::string& url, const std::string& api_key, const std::string& body,
                   std::chrono::milliseconds timeout, const RequestControl& control = {});

}  // namespace littletales
