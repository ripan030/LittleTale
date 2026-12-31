#pragma once

#include <memory>
#include <optional>
#include <ostream>
#include <string>

#include "llm/model_usage.h"
#include "llm/request_control.h"
#include "scoring/scoring_config.h"

namespace littletales::scoring {

struct JudgeRequest {
    std::string input;  // The story, from judgeInput()
    Rubric rubric;
    int stage = 1;
    int draft = 1;
};

struct JudgeReply {
    std::optional<Judgement> judgement;  // Empty if the judge could not answer
    std::string error;
    std::string body;  // As received
    long latency_ms = 0;
    std::optional<ModelUsage> usage;  // Also when there is no judgement
};

class IStoryJudge {
public:
    virtual ~IStoryJudge() = default;
    virtual JudgeReply judge(const JudgeRequest& request, const RequestControl& control) = 0;
    virtual std::string modelName() const = 0;
    // What was made of an answer, for the log
    virtual void note(const std::string&, const std::string& = "") {}
};

// A Gemini decision model, asked once: a draft it cannot judge is shown unscored
class DecisionJudge final : public IStoryJudge {
public:
    DecisionJudge(std::string api_key, std::string model, std::chrono::milliseconds timeout);
    JudgeReply judge(const JudgeRequest& request, const RequestControl& control) override;
    std::string modelName() const override { return model_; }

private:
    const std::string api_key_;
    const std::string model_;
    const std::chrono::milliseconds timeout_;
};

// Gives everything full marks, for the mock mode
class DummyJudge final : public IStoryJudge {
public:
    JudgeReply judge(const JudgeRequest& request, const RequestControl& control) override;
    std::string modelName() const override { return "dummy-judge-v1"; }
};

// Debug log of what the judge was sent and said, next to the writer's prompts
class LoggingJudge final : public IStoryJudge {
public:
    LoggingJudge(std::unique_ptr<IStoryJudge> inner, std::shared_ptr<std::ostream> out)
        : inner_(std::move(inner)), out_(std::move(out)) {}
    JudgeReply judge(const JudgeRequest& request, const RequestControl& control) override;
    std::string modelName() const override { return inner_->modelName(); }
    void note(const std::string& line, const std::string& details = "") override;

private:
    const std::unique_ptr<IStoryJudge> inner_;
    const std::shared_ptr<std::ostream> out_;
};

}  // namespace littletales::scoring
