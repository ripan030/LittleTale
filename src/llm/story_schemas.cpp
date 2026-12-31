#include "llm/story_schemas.h"

#include <fstream>
#include <stdexcept>

namespace littletales {

namespace {

nlohmann::json loadJsonFileOrThrow(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open schema config file: " + path);
    }

    nlohmann::json parsed = nlohmann::json::parse(file, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
        throw std::runtime_error("Malformed JSON object in schema config file: " + path);
    }
    return parsed;
}

} // namespace

StorySchemaSet StorySchemaSet::loadFromFiles(
    const std::string& stage1_path,
    const std::string& stage2_path) {
    StorySchemaSet set;
    set.stage1_schema = loadJsonFileOrThrow(stage1_path);
    set.stage2_schema = loadJsonFileOrThrow(stage2_path);
    return set;
}

} // namespace littletales
