#include <gtest/gtest.h>
#include "llm/fallback_llm_provider.h"
#include "llm/gemini_provider.h"
#include "llm/http_post.h"

using namespace littletales;
using K = LLMErrorKind;

namespace {

// Replays a script of outcomes (K::None means success) and counts calls.
class FakeProvider : public ILLMProvider {
public:
    FakeProvider(std::string name, std::vector<K> script)
        : name_(std::move(name)), script_(std::move(script)) {}

    LLMResponse generate(const std::string&, GenerationStage,
                         const RequestControl& = {}) override {
        const K kind = script_.at(calls++);
        LLMResponse response;
        response.success = kind == K::None;
        response.error_kind = kind;
        response.error_message = response.success ? "" : name_ + " failed";
        response.model_name = name_;
        response.usage = {{name_, 10, 0, 1, 0}};
        return response;
    }
    std::string modelName() const override { return name_; }

    std::size_t calls = 0;

private:
    std::string name_;
    std::vector<K> script_;
};

struct Outcome {
    LLMResponse response;
    std::size_t primary_calls;
    std::size_t fallback_calls;
    std::vector<std::chrono::milliseconds> sleeps;
};

Outcome run(std::vector<K> primary_script, std::vector<K> fallback_script = {}) {
    auto primary = std::make_unique<FakeProvider>("primary", std::move(primary_script));
    auto fallback = std::make_unique<FakeProvider>("fallback", std::move(fallback_script));
    const FakeProvider* p = primary.get();
    const FakeProvider* f = fallback.get();

    std::vector<std::unique_ptr<ILLMProvider>> providers;
    providers.push_back(std::move(primary));
    providers.push_back(std::move(fallback));

    Outcome result;
    FallbackLLMProvider llm(std::move(providers), {},
        [&](std::chrono::milliseconds d) { result.sleeps.push_back(d); });
    result.response = llm.generate("prompt", GenerationStage::STAGE_1_INTRO);
    result.primary_calls = p->calls;
    result.fallback_calls = f->calls;
    return result;
}

LLMResponse parse(const std::string& body) {
    LLMResponse response;
    GeminiProvider::parseResponseBody(body, response);
    return response;
}

} // namespace

TEST(FallbackProviderTest, SuccessUsesPrimaryOnly) {
    const Outcome r = run({K::None});
    EXPECT_TRUE(r.response.success);
    EXPECT_EQ(r.primary_calls, 1u);
    EXPECT_EQ(r.fallback_calls, 0u);
}

TEST(FallbackProviderTest, TransientErrorIsRetriedAfterADelay) {
    const Outcome r = run({K::Transient, K::None});
    EXPECT_TRUE(r.response.success);
    EXPECT_EQ(r.primary_calls, 2u);
    EXPECT_EQ(r.fallback_calls, 0u);
    ASSERT_EQ(r.sleeps.size(), 1u);
    EXPECT_GE(r.sleeps[0].count(), 1000);
    EXPECT_LE(r.sleeps[0].count(), 1500);
}

TEST(FallbackProviderTest, FallsBackAfterRepeatedTransientErrors) {
    const Outcome r = run({K::Transient, K::Transient}, {K::None});
    EXPECT_TRUE(r.response.success);
    EXPECT_EQ(r.response.model_name, "fallback");
    EXPECT_EQ(r.primary_calls, 2u);
}

TEST(FallbackProviderTest, UnavailableModelFallsBackAtOnce) {
    const Outcome r = run({K::ModelUnavailable}, {K::None});
    EXPECT_EQ(r.response.model_name, "fallback");
    EXPECT_EQ(r.primary_calls, 1u);
    EXPECT_TRUE(r.sleeps.empty());
}

TEST(FallbackProviderTest, BlockedAndFatalStopImmediately) {
    for (const K kind : {K::Blocked, K::Fatal}) {
        const Outcome r = run({kind});
        EXPECT_FALSE(r.response.success);
        EXPECT_EQ(r.response.error_kind, kind);
        EXPECT_EQ(r.primary_calls, 1u);
        EXPECT_EQ(r.fallback_calls, 0u);
    }
}

TEST(FallbackProviderTest, ReportsEveryFailureWhenAllModelsFail) {
    const Outcome r = run({K::Transient, K::Transient}, {K::Transient, K::Transient});
    EXPECT_FALSE(r.response.success);
    EXPECT_EQ(r.fallback_calls, 2u);
    EXPECT_NE(r.response.error_message.find("primary (attempt 2)"), std::string::npos);
    EXPECT_NE(r.response.error_message.find("fallback (attempt 2)"), std::string::npos);
}

TEST(HttpClassificationTest, HttpStatus) {
    for (const long code : {500, 502, 503, 504}) {
        EXPECT_EQ(classifyHttpStatus(code), K::Transient) << code;
    }
    EXPECT_EQ(classifyHttpStatus(404), K::ModelUnavailable);
    EXPECT_EQ(classifyHttpStatus(429), K::RateLimited);
    EXPECT_EQ(classifyHttpStatus(400), K::Fatal);
    EXPECT_EQ(classifyHttpStatus(400, R"({"reason": "API_KEY_INVALID"})"),
              K::KeyRejected);
    for (const long code : {401, 403}) {
        EXPECT_EQ(classifyHttpStatus(code), K::KeyRejected) << code;
    }
}

TEST(FallbackProviderTest, OfflineSlowAndRateLimitedAreRetried) {
    for (const K kind : {K::Offline, K::TooSlow, K::RateLimited}) {
        const Outcome r = run({kind, kind}, {K::None});
        EXPECT_TRUE(r.response.success);
        EXPECT_EQ(r.primary_calls, 2u);
    }
}

TEST(FallbackProviderTest, ARejectedKeyStopsAtOnce) {
    const Outcome r = run({K::KeyRejected});
    EXPECT_EQ(r.response.error_kind, K::KeyRejected);
    EXPECT_EQ(r.fallback_calls, 0u);
}

TEST(FallbackProviderTest, AsksNoModelOnceTheTimeIsUp) {
    auto primary = std::make_unique<FakeProvider>("primary", std::vector<K>{});
    const FakeProvider* p = primary.get();
    std::vector<std::unique_ptr<ILLMProvider>> providers;
    providers.push_back(std::move(primary));
    FallbackLLMProvider llm(std::move(providers));

    const RequestControl spent{std::chrono::milliseconds(0)};
    EXPECT_EQ(llm.generate("prompt", GenerationStage::STAGE_1_INTRO, spent).error_kind,
              K::TooSlow);
    EXPECT_EQ(p->calls, 0u);
}

TEST(HttpClassificationTest, NetworkError) {
    EXPECT_EQ(classifyNetworkError(CURLE_COULDNT_RESOLVE_HOST), K::Offline);
    EXPECT_EQ(classifyNetworkError(CURLE_COULDNT_CONNECT), K::Offline);
    EXPECT_EQ(classifyNetworkError(CURLE_OPERATION_TIMEDOUT), K::TooSlow);
    EXPECT_EQ(classifyNetworkError(CURLE_RECV_ERROR), K::Transient);
}

TEST(GeminiClassificationTest, ResponseBody) {
    EXPECT_EQ(parse(R"({"promptFeedback":{"blockReason":"SAFETY"}})").error_kind, K::Blocked);
    EXPECT_EQ(parse(R"({"candidates":[{"finishReason":"SAFETY"}]})").error_kind, K::Blocked);
    EXPECT_EQ(parse("not json").error_kind, K::Transient);
    EXPECT_EQ(parse(R"({"candidates":[{"finishReason":"MAX_TOKENS"}]})").error_kind, K::Transient);

    const LLMResponse ok = parse(R"({"candidates":[{"content":{"parts":[{"text":"{}"}]}}]})");
    EXPECT_TRUE(ok.success);
    EXPECT_EQ(ok.raw_json_text, "{}");
}

TEST(FallbackProviderTest, KeepsTheTokensOfEveryAttempt) {
    const auto answered = run({K::Transient, K::Transient}, {K::None});
    ASSERT_EQ(answered.response.usage.size(), 3u);
    EXPECT_EQ(answered.response.usage[0].model, "primary");
    EXPECT_EQ(answered.response.usage[2].model, "fallback");

    const auto failed = run({K::Transient, K::Transient}, {K::Transient, K::Transient});
    EXPECT_EQ(failed.response.usage.size(), 4u);
}
