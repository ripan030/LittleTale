#include "validation/story_validator.h"
#include "common/text.h"
#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <unordered_set>

#include <nlohmann/json-schema.hpp>

namespace littletales {

namespace {

// Thrown by the hydration helpers when a domain invariant is violated.
// Never escapes this file: validateStage1/2 convert it into a Result.
class DomainError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

std::string toLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

// Strips optional markdown code fences (```json ... ```) if an LLM wraps its response.
std::string stripMarkdownFences(const std::string& raw) {
    std::string trimmed = trim(raw);
    if (trimmed.rfind("```", 0) != 0) {
        return trimmed;
    }

    const size_t first_newline = trimmed.find('\n');
    if (first_newline == std::string::npos) {
        return trimmed;
    }

    const size_t closing_fence = trimmed.rfind("```");
    if (closing_fence == std::string::npos || closing_fence <= first_newline) {
        return trimmed;
    }

    return trim(trimmed.substr(first_newline + 1, closing_fence - first_newline - 1));
}

Result<nlohmann::json, ValidationError> parseJsonObject(const std::string& raw_json) {
    const std::string cleaned = stripMarkdownFences(raw_json);
    if (cleaned.empty()) {
        return Result<nlohmann::json, ValidationError>::failure(ValidationError::INVALID_JSON, "LLM response is empty.");
    }

    nlohmann::json parsed = nlohmann::json::parse(cleaned, nullptr, false);
    if (parsed.is_discarded()) {
        return Result<nlohmann::json, ValidationError>::failure(ValidationError::INVALID_JSON, "Malformed JSON syntax (possibly truncated output).");
    }
    if (!parsed.is_object()) {
        return Result<nlohmann::json, ValidationError>::failure(ValidationError::INVALID_JSON, "Root JSON value must be an object.");
    }
    return Result<nlohmann::json, ValidationError>::success(std::move(parsed));
}

// Reads obj[key] as a string, trims it, and rejects blank values.
std::string requireNonBlank(const nlohmann::json& obj, const char* key, const std::string& where) {
    std::string value = trim(obj.at(key).get<std::string>());
    if (value.empty()) {
        throw DomainError(where + " '" + key + "' must not be blank.");
    }
    return value;
}

// One paragraph per non-blank line, in case the model put several into one item
std::vector<std::string> splitParagraphs(const std::string& content) {
    std::vector<std::string> paragraphs;
    size_t start = 0;
    while (start <= content.size()) {
        size_t end = content.find('\n', start);
        if (end == std::string::npos) {
            end = content.size();
        }
        std::string line = trim(content.substr(start, end - start));
        if (!line.empty()) {
            paragraphs.push_back(std::move(line));
        }
        start = end + 1;
    }
    return paragraphs;
}

std::vector<std::string> requireNonBlankStringArray(
    const nlohmann::json& arr, const std::string& where) {
    std::vector<std::string> out;
    out.reserve(arr.size());
    for (size_t i = 0; i < arr.size(); ++i) {
        std::string item = trim(arr[i].get<std::string>());
        if (item.empty()) {
            throw DomainError(where + "[" + std::to_string(i) + "] must not be blank.");
        }
        out.push_back(std::move(item));
    }
    return out;
}

std::vector<Chapter> hydrateChapters(
    const nlohmann::json& chapters_json,
    int expected_start_number) {
    if (!chapters_json.is_array() ||
        chapters_json.size() != kChaptersPerStage) {
        throw DomainError("Expected exactly " +
            std::to_string(kChaptersPerStage) + " chapters.");
    }

    std::vector<Chapter> chapters;
    chapters.reserve(chapters_json.size());

    for (size_t i = 0; i < chapters_json.size(); ++i) {
        const auto& item = chapters_json[i];
        const int expected_num = expected_start_number + static_cast<int>(i);
        const std::string where = "Chapter " + std::to_string(expected_num);

        Chapter ch;
        ch.chapter_number = item.at("chapter_number").get<int>();
        if (ch.chapter_number != expected_num) {
            throw DomainError("Invalid chapter_number at index " + std::to_string(i) +
                ": expected " + std::to_string(expected_num) +
                ", got " + std::to_string(ch.chapter_number) + ".");
        }

        ch.title = requireNonBlank(item, "title", where);

        for (const auto& text : requireNonBlankStringArray(item.at("paragraphs"),
                                                           where + " paragraphs")) {
            for (auto& paragraph : splitParagraphs(text)) {
                ch.paragraphs.push_back(std::move(paragraph));
            }
        }

        chapters.push_back(std::move(ch));
    }

    return chapters;
}

Stage1Payload hydrateStage1(const nlohmann::json& doc) {
    Stage1Payload payload;

    payload.title = requireNonBlank(doc, "title", "Stage 1");

    const auto& chars_json = doc.at("characters");
    payload.characters.reserve(chars_json.size());
    for (size_t i = 0; i < chars_json.size(); ++i) {
        const std::string where = "Character " + std::to_string(i);
        Character c;
        c.name = requireNonBlank(chars_json[i], "name", where);
        c.description = requireNonBlank(chars_json[i], "description", where);
        payload.characters.push_back(std::move(c));
    }

    payload.chapters = hydrateChapters(doc.at("chapters"), 1);

    const auto& inter_json = doc.at("interaction");
    payload.interaction.prompt = requireNonBlank(inter_json, "question", "Interaction");

    const auto& choices_json = inter_json.at("choices");
    if (choices_json.size() != kChoicesPerStory) {
        throw DomainError("Interaction must contain exactly " +
            std::to_string(kChoicesPerStory) + " choices.");
    }

    std::unordered_set<std::string> seen_choice_ids;
    payload.interaction.choices.reserve(choices_json.size());

    for (size_t i = 0; i < choices_json.size(); ++i) {
        const auto& c_json = choices_json[i];
        const std::string where = "Choice " + std::to_string(i);

        Choice choice;
        choice.choice_id = requireNonBlank(c_json, "id", where);
        choice.label = requireNonBlank(c_json, "text", where);

        choice.picture = c_json.at("picture").get<std::string>();

        const auto& outline_json = c_json.at("branch_outline");
        choice.branch_outline.events =
            requireNonBlankStringArray(outline_json.at("events"), where + " branch_outline.events");
        choice.branch_outline.ending_direction =
            requireNonBlank(outline_json, "ending_direction", where + " branch_outline");

        if (!seen_choice_ids.insert(choice.choice_id).second) {
            throw DomainError("Duplicate choice id detected: '" + choice.choice_id + "'.");
        }
        payload.interaction.choices.push_back(std::move(choice));
    }

    payload.summary = requireNonBlank(doc, "story_summary", "Stage 1");
    payload.story_state = doc.at("story_state");
    payload.problem_kind = doc.at("plan").at("problem_kind").get<std::string>();
    payload.friend_kind = doc.at("plan").at("friend_kind").get<std::string>();
    return payload;
}

Stage2Payload hydrateStage2(const nlohmann::json& doc) {
    Stage2Payload payload;

    const int stage2_start_chapter = kChaptersPerStage + 1;
    payload.chapters = hydrateChapters(doc.at("chapters"), stage2_start_chapter);

    const auto& ending_json = doc.at("ending");
    payload.ending = requireNonBlank(ending_json, "description", "Ending");

    payload.summary = requireNonBlank(doc, "story_summary", "Stage 2");
    payload.story_state = doc.at("story_state");
    return payload;
}

// Runs a hydration function and converts any exception into a failed Result,
// so no exception ever escapes validateStage1/2.
template <typename Payload, typename Fn>
Result<Payload, ValidationError> runHydration(const char* stage_name, Fn&& fn) {
    try {
        return Result<Payload, ValidationError>::success(fn());
    } catch (const DomainError& e) {
        return Result<Payload, ValidationError>::failure(
            ValidationError::DOMAIN_INVARIANT_FAILED, e.what());
    } catch (const nlohmann::json::exception& e) {
        // Missing key / wrong type that slipped past the schema check.
        return Result<Payload, ValidationError>::failure(
            ValidationError::SCHEMA_VALIDATION_FAILED,
            std::string(stage_name) + " payload structure mismatch: " + e.what());
    } catch (const std::exception& e) {
        return Result<Payload, ValidationError>::failure(
            ValidationError::DOMAIN_INVARIANT_FAILED,
            std::string(stage_name) + " hydration failed: " + e.what());
    }
}

} // namespace

struct StoryValidator::Impl {
    nlohmann::json_schema::json_validator stage1_validator;
    nlohmann::json_schema::json_validator stage2_validator;

    Impl(const nlohmann::json& stage1_raw_schema,
         const nlohmann::json& stage2_raw_schema) {
        nlohmann::json s1 = StoryValidator::convertGeminiSchemaToDraft07(stage1_raw_schema, true);
        nlohmann::json s2 = StoryValidator::convertGeminiSchemaToDraft07(stage2_raw_schema, true);

        stage1_validator.set_root_schema(s1);
        stage2_validator.set_root_schema(s2);
    }
};

StoryValidator::StoryValidator(
    const nlohmann::json& stage1_gemini_schema,
    const nlohmann::json& stage2_gemini_schema)
    : impl_(std::make_unique<Impl>(stage1_gemini_schema, stage2_gemini_schema)) {}

StoryValidator::~StoryValidator() = default;

nlohmann::json StoryValidator::convertGeminiSchemaToDraft07(
    const nlohmann::json& gemini_schema,
    bool forbid_additional_properties) {
    if (!gemini_schema.is_object()) {
        return gemini_schema;
    }

    nlohmann::json out = nlohmann::json::object();

    for (const auto& [key, val] : gemini_schema.items()) {
        // Strip Gemini-specific ordering hints that aren't part of Draft-07
        if (key == "propertyOrdering") {
            continue;
        }

        if (key == "type" && val.is_string()) {
            out["type"] = toLowerAscii(val.get<std::string>());
        } else if (key == "properties" && val.is_object()) {
            nlohmann::json props = nlohmann::json::object();
            for (const auto& [prop_name, prop_schema] : val.items()) {
                props[prop_name] = convertGeminiSchemaToDraft07(
                    prop_schema, forbid_additional_properties);
            }
            out["properties"] = std::move(props);
        } else if (key == "items" && val.is_object()) {
            out["items"] = convertGeminiSchemaToDraft07(val, forbid_additional_properties);
        } else {
            out[key] = val;
        }
    }

    if (out.contains("type") && out["type"] == "object") {
        if (!out.contains("$schema")) {
            out["$schema"] = "http://json-schema.org/draft-07/schema#";
        }
        if (forbid_additional_properties && !out.contains("additionalProperties")) {
            out["additionalProperties"] = false;
        }
    }

    return out;
}

Result<Stage1Payload, ValidationError> StoryValidator::validateStage1(const std::string& raw_json) const {
    auto parsed_res = parseJsonObject(raw_json);
    if (!parsed_res.ok) {
        return Result<Stage1Payload, ValidationError>::failure(parsed_res.error, parsed_res.message);
    }
    const nlohmann::json& doc = parsed_res.value;

    // Pass 1: Draft-07 JSON Schema validation via pboettch/json-schema-validator
    try {
        impl_->stage1_validator.validate(doc);
    } catch (const std::exception& e) {
        return Result<Stage1Payload, ValidationError>::failure(ValidationError::SCHEMA_VALIDATION_FAILED,
            std::string("Stage 1 schema validation failed: ") + e.what());
    }

    // Pass 2: Domain invariants & DTO hydration (exception-safe)
    return runHydration<Stage1Payload>("Stage 1", [&] { return hydrateStage1(doc); });
}

Result<Stage2Payload, ValidationError> StoryValidator::validateStage2(const std::string& raw_json) const {
    auto parsed_res = parseJsonObject(raw_json);
    if (!parsed_res.ok) {
        return Result<Stage2Payload, ValidationError>::failure(parsed_res.error, parsed_res.message);
    }
    const nlohmann::json& doc = parsed_res.value;

    // Pass 1: Draft-07 JSON Schema validation via pboettch/json-schema-validator
    try {
        impl_->stage2_validator.validate(doc);
    } catch (const std::exception& e) {
        return Result<Stage2Payload, ValidationError>::failure(ValidationError::SCHEMA_VALIDATION_FAILED,
            std::string("Stage 2 schema validation failed: ") + e.what());
    }

    // Pass 2: Domain invariants & DTO hydration (exception-safe)
    return runHydration<Stage2Payload>("Stage 2", [&] { return hydrateStage2(doc); });
}

} // namespace littletales
