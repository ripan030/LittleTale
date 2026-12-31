#pragma once

#include "llm_provider.h"
#include <memory>
#include <ostream>
#include <string>
#include <utility>

namespace littletales {

// Debug log: writes each prompt and the reply to it, exactly as they were, and
// passes both through unchanged. The text includes the child's details.
class LoggingLLMProvider : public ILLMProvider {
public:
    LoggingLLMProvider(std::unique_ptr<ILLMProvider> inner,
                       std::shared_ptr<std::ostream> out)
        : inner_(std::move(inner)), out_(std::move(out)) {}

    LLMResponse generate(const std::string& prompt, GenerationStage stage,
                         const RequestControl& control = {}) override {
        const char* name =
            stage == GenerationStage::STAGE_1_INTRO ? "stage 1" : "stage 2";
        // Written before the call, so a request that hangs can still be seen
        *out_ << "===== LLM PROMPT (" << name << ") =====\n" << prompt << std::endl;

        LLMResponse response = inner_->generate(prompt, stage, control);
        std::int64_t in = 0, out = 0;
        for (const auto& usage : response.usage) {
            in += usage.input_tokens;
            out += usage.output_tokens + usage.thought_tokens;
        }
        *out_ << "===== LLM REPLY (" << name << ", " << response.model_name << ", "
              << response.latency_ms << " ms, " << in << " in, " << out
              << " out) =====\n"
              << (response.success ? response.raw_json_text
                                   : "FAILED: " + response.error_message)
              << "\n===== END =====" << std::endl;
        return response;
    }

    std::string modelName() const override { return inner_->modelName(); }

private:
    const std::unique_ptr<ILLMProvider> inner_;
    const std::shared_ptr<std::ostream> out_;  // The judge writes here too
};

}  // namespace littletales
