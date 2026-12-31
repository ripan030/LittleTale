#include "gemini_provider.h"
#include <chrono>

namespace littletales {

namespace {

constexpr std::chrono::milliseconds kRequestTimeout{30000};

}  // namespace

GeminiProvider::GeminiProvider(std::string api_key, std::string model_name,
    StorySchemaSet schemas, std::string base_url)
    : api_key_(std::move(api_key)),
      model_name_(std::move(model_name)),
      schemas_{std::move(schemas)},
      base_url_(std::move(base_url)) {}

nlohmann::json GeminiProvider::buildRequestPayload(const std::string& prompt, GenerationStage stage) const {
    nlohmann::json payload;

    payload["contents"] = nlohmann::json::array({
        {
            {"role", "user"},
            {"parts", nlohmann::json::array({{{"text", prompt}}})}
        }
    });

    // Strict child-safety guardrails (HLD Section 10.2)
    payload["safetySettings"] = nlohmann::json::array({
        {{"category", "HARM_CATEGORY_HARASSMENT"}, {"threshold", "BLOCK_LOW_AND_ABOVE"}},
        {{"category", "HARM_CATEGORY_HATE_SPEECH"}, {"threshold", "BLOCK_LOW_AND_ABOVE"}},
        {{"category", "HARM_CATEGORY_SEXUALLY_EXPLICIT"}, {"threshold", "BLOCK_LOW_AND_ABOVE"}},
        {{"category", "HARM_CATEGORY_DANGEROUS_CONTENT"}, {"threshold", "BLOCK_LOW_AND_ABOVE"}}
    });

    nlohmann::json gen_config;
    gen_config["temperature"] = (stage == GenerationStage::STAGE_1_INTRO) ? 0.7 : 0.6;
    gen_config["responseMimeType"] = "application/json";
    gen_config["responseSchema"] = (stage == GenerationStage::STAGE_1_INTRO) ? schemas_.stage1_schema : schemas_.stage2_schema;

    payload["generationConfig"] = gen_config;
    return payload;
}

void GeminiProvider::parseResponseBody(const std::string& body, LLMResponse& response) {
    try {
        const auto parsed = nlohmann::json::parse(body);

        // Extract telemetry
        if (parsed.contains("usageMetadata")) {
            const auto& usage = parsed.at("usageMetadata");
            response.usage.push_back({response.model_name,
                                      usage.value("promptTokenCount", std::int64_t{0}),
                                      usage.value("cachedContentTokenCount", std::int64_t{0}),
                                      usage.value("candidatesTokenCount", std::int64_t{0}),
                                      usage.value("thoughtsTokenCount", std::int64_t{0})});
        }

        // No candidates means the prompt itself was blocked (promptFeedback)
        if (!parsed.contains("candidates") || parsed.at("candidates").empty()) {
            response.error_kind = LLMErrorKind::Blocked;
            response.error_message = "No candidates returned (possibly blocked by safety filter).";
            return;
        }

        const auto& candidate = parsed.at("candidates").at(0);
        const std::string finish = candidate.value("finishReason", "");
        if (finish == "SAFETY" || finish == "PROHIBITED_CONTENT" ||
            finish == "BLOCKLIST" || finish == "SPII") {
            response.error_kind = LLMErrorKind::Blocked;
            response.error_message = "Generation blocked due to child safety filter.";
            return;
        }

        response.raw_json_text = candidate.at("content").at("parts").at(0).at("text").get<std::string>();
        response.success = true;
    } catch (const std::exception& e) {
        response.error_kind = LLMErrorKind::Transient;
        response.error_message = std::string("JSON parse error: ") + e.what();
    }
}

LLMResponse GeminiProvider::generate(const std::string& prompt, GenerationStage stage,
                                     const RequestControl& control) {
    const HttpReply reply = postJson(base_url_ + "models/" + model_name_ + ":generateContent",
                                     api_key_, buildRequestPayload(prompt, stage).dump(),
                                     kRequestTimeout, control);
    LLMResponse response;
    response.model_name = model_name_;
    response.latency_ms = reply.latency_ms;
    if (reply.error != LLMErrorKind::None) {
        response.error_kind = reply.error;
        response.error_message = reply.message;
        return response;
    }
    parseResponseBody(reply.body, response);
    return response;
}

} // namespace littletales
