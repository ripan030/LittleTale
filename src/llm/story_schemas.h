#pragma once

#include <string>
#include <nlohmann/json.hpp>

namespace littletales {

struct StorySchemaSet {
    nlohmann::json stage1_schema;
    nlohmann::json stage2_schema;

    // Loads and parses config/stage1_gemini_schema.json and config/stage2_gemini_schema.json.
    // Throws std::runtime_error if either file cannot be opened or contains invalid JSON.
    static StorySchemaSet loadFromFiles(
        const std::string& stage1_path,
        const std::string& stage2_path);
};

} // namespace littletales
