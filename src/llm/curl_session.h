#pragma once

#include <curl/curl.h>
#include <stdexcept>

namespace littletales {

// libcurl's global setup. It is not safe to run while other threads exist, so
// hold one of these for the whole program, created before any thread starts.
class CurlSession {
public:
    CurlSession() {
        if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
            throw std::runtime_error("Failed to initialize libcurl.");
        }
    }
    ~CurlSession() { curl_global_cleanup(); }

    CurlSession(const CurlSession&) = delete;
    CurlSession& operator=(const CurlSession&) = delete;
};

}  // namespace littletales
