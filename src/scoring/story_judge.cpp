#include "scoring/story_judge.h"

#include <nlohmann/json.hpp>

#include "llm/http_post.h"

namespace littletales::scoring {

namespace {

// Read apart from the answers: an unusable reply is charged too
std::optional<ModelUsage> decisionUsage(const std::string& body, const std::string& model) {
    try {
        const auto usage = nlohmann::json::parse(body).at("usage");
        return ModelUsage{model, usage.value("total_input_tokens", std::int64_t{0}), 0,
                          usage.value("total_output_tokens", std::int64_t{0}), 0};
    } catch (const nlohmann::json::exception&) {
        return std::nullopt;
    }
}

}  // namespace

DecisionJudge::DecisionJudge(std::string api_key, std::string model,
                             std::chrono::milliseconds timeout)
    : api_key_(std::move(api_key)), model_(std::move(model)), timeout_(timeout) {}

JudgeReply DecisionJudge::judge(const JudgeRequest& request, const RequestControl& control) {
    const HttpReply http = postJson(
        std::string(kGeminiApiUrl) + "decisions", api_key_,
        decisionRequest(request.input, request.rubric, model_).dump(), timeout_, control);

    JudgeReply reply;
    reply.body = http.body;
    reply.latency_ms = http.latency_ms;
    if (http.error != LLMErrorKind::None) {
        reply.error = http.message;
    } else {
        reply.usage = decisionUsage(http.body, model_);
        reply.judgement = parseDecisionReply(http.body, request.rubric, reply.error);
    }
    return reply;
}

JudgeReply DummyJudge::judge(const JudgeRequest& request, const RequestControl&) {
    Judgement judgement;
    for (const auto& gate : request.rubric.gates) judgement.gates[gate.key] = 1.0;
    for (const auto& factor : request.rubric.factors) judgement.factors[factor.key] = kLevels - 1;
    JudgeReply reply;
    reply.judgement = std::move(judgement);
    reply.usage = ModelUsage{modelName(), 300, 0, 0, 0};
    return reply;
}

JudgeReply LoggingJudge::judge(const JudgeRequest& request, const RequestControl& control) {
    const std::string which = "(stage " + std::to_string(request.stage) + ", draft " +
                              std::to_string(request.draft) + ", " + inner_->modelName();
    // Written before the call, so a request that hangs can still be seen
    *out_ << "===== JUDGE INPUT " << which << ") =====\n"
          << decisionRequest(request.input, request.rubric, inner_->modelName()).dump(2)
          << std::endl;

    JudgeReply reply = inner_->judge(request, control);
    const auto in = reply.usage ? reply.usage->input_tokens : 0;
    const auto out = reply.usage ? reply.usage->output_tokens : 0;
    *out_ << "===== JUDGE OUTPUT " << which << ", " << reply.latency_ms << " ms, " << in
          << " in, " << out << " out) =====\n";
    if (!reply.judgement) *out_ << "FAILED: " << reply.error << "\n";
    *out_ << reply.body << "\n===== END =====" << std::endl;
    return reply;
}

void LoggingJudge::note(const std::string& line, const std::string& details) {
    *out_ << "===== VERDICT: " << line << " =====\n";
    if (!details.empty()) *out_ << details << "===== END =====\n";
    out_->flush();
}

}  // namespace littletales::scoring
