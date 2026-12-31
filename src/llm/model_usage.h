#pragma once

#include <cstdint>
#include <string>

namespace littletales {

// The tokens one reply reported
struct ModelUsage {
    std::string model;  // The one asked
    std::int64_t input_tokens = 0;    // Includes the cached ones
    std::int64_t cached_tokens = 0;
    std::int64_t output_tokens = 0;
    std::int64_t thought_tokens = 0;  // Charged as output
};

}  // namespace littletales
