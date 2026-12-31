#include "llm/http_post.h"

#include <algorithm>

namespace littletales {

namespace {

size_t append(void* data, size_t size, size_t count, void* out) {
    static_cast<std::string*>(out)->append(static_cast<char*>(data), size * count);
    return size * count;
}

// Non-zero aborts the request
int stopIfCancelled(void* control, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    return static_cast<const RequestControl*>(control)->cancelled() ? 1 : 0;
}

}  // namespace

LLMErrorKind classifyHttpStatus(long http_code, const std::string& body) {
    switch (http_code) {
        case 400:
            // A bad key is reported as a bad request; only the body tells them apart
            return body.find("API_KEY_INVALID") != std::string::npos
                       ? LLMErrorKind::KeyRejected
                       : LLMErrorKind::Fatal;
        case 401:
        case 403:
            return LLMErrorKind::KeyRejected;
        case 429:
            return LLMErrorKind::RateLimited;
        case 500:
        case 502:
        case 503:
        case 504:
            return LLMErrorKind::Transient;
        case 404:
            return LLMErrorKind::ModelUnavailable;
        default:
            return LLMErrorKind::Fatal;
    }
}

LLMErrorKind classifyNetworkError(CURLcode code) {
    switch (code) {
        case CURLE_COULDNT_RESOLVE_PROXY:
        case CURLE_COULDNT_RESOLVE_HOST:
        case CURLE_COULDNT_CONNECT:
            return LLMErrorKind::Offline;
        case CURLE_OPERATION_TIMEDOUT:
            return LLMErrorKind::TooSlow;
        default:
            return LLMErrorKind::Transient;
    }
}

HttpReply postJson(const std::string& url, const std::string& api_key, const std::string& body,
                   std::chrono::milliseconds timeout, const RequestControl& control) {
    HttpReply reply;
    if (control.cancelled() || control.expired()) {
        reply.error = control.cancelled() ? LLMErrorKind::Cancelled : LLMErrorKind::TooSlow;
        reply.message = control.cancelled() ? "Cancelled." : "Out of time.";
        return reply;
    }
    CURL* curl = curl_easy_init();
    if (!curl) {
        reply.error = LLMErrorKind::Fatal;
        reply.message = "Failed to initialize libcurl handle.";
        return reply;
    }

    curl_slist* headers = curl_slist_append(nullptr, "Content-Type: application/json");
    headers = curl_slist_append(headers, ("x-goog-api-key: " + api_key).c_str());
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()));
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, append);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &reply.body);
    // 0 would mean no timeout at all
    const auto limit = std::max(std::min(timeout, control.remaining()),
                                std::chrono::milliseconds(1));
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, static_cast<long>(limit.count()));
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, stopIfCancelled);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &control);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);

    const auto start = std::chrono::steady_clock::now();
    const CURLcode code = curl_easy_perform(curl);
    reply.latency_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::steady_clock::now() - start)
                           .count();
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &reply.status);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (code == CURLE_ABORTED_BY_CALLBACK) {
        reply.error = LLMErrorKind::Cancelled;
        reply.message = "Cancelled.";
    } else if (code != CURLE_OK) {
        reply.error = classifyNetworkError(code);
        reply.message = std::string("Network error: ") + curl_easy_strerror(code);
    } else if (reply.status != 200) {
        reply.error = classifyHttpStatus(reply.status, reply.body);
        reply.message = "HTTP " + std::to_string(reply.status) + ": " + reply.body.substr(0, 300);
    }
    return reply;
}

}  // namespace littletales
