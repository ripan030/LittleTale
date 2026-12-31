#include <gtest/gtest.h>
#include "app/app_context.h"
#include "mock_app.h"
#include "llm/curl_session.h"
#include "llm/dummy_llm_provider.h"
#include "llm/fallback_llm_provider.h"
#include "llm/gemini_provider.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdlib>
#include <future>
#include <thread>

using namespace littletales;
using namespace std::chrono_literals;

namespace {

// Cancels a call to `llm` shortly after it starts, and returns its result.
// A call that ignores this would take far longer than the test allows.
LLMResponse cancelDuringCall(ILLMProvider& llm) {
    RequestControl control;
    auto call = std::async(std::launch::async, [&llm, &control] {
        return llm.generate("prompt", GenerationStage::STAGE_1_INTRO, control);
    });
    std::this_thread::sleep_for(100ms);
    const auto cancelled_at = std::chrono::steady_clock::now();
    control.cancel();
    LLMResponse response = call.get();
    EXPECT_LT(std::chrono::steady_clock::now() - cancelled_at, 5s);
    return response;
}

// Always fails in a way that is worth retrying
class BusyProvider : public ILLMProvider {
public:
    LLMResponse generate(const std::string&, GenerationStage,
                         const RequestControl& = {}) override {
        ++calls;
        LLMResponse response;
        response.error_kind = LLMErrorKind::Transient;
        return response;
    }
    std::string modelName() const override { return "busy"; }
    int calls = 0;
};

}  // namespace

TEST(CancelTest, StopsASlowMockButNotTheNextCall) {
    DummyLLMProvider llm(200ms);
    EXPECT_EQ(cancelDuringCall(llm).error_kind, LLMErrorKind::Cancelled);
    EXPECT_TRUE(llm.generate("prompt", GenerationStage::STAGE_1_INTRO).success);
}

TEST(CancelTest, ASlowMockRunsOutOfTime) {
    DummyLLMProvider llm(60s);
    const RequestControl control(50ms);
    EXPECT_EQ(llm.generate("prompt", GenerationStage::STAGE_1_INTRO, control).error_kind,
              LLMErrorKind::TooSlow);
}

TEST(CancelTest, StopsTheWaitBeforeARetry) {
    auto busy = std::make_unique<BusyProvider>();
    const BusyProvider& seen = *busy;
    std::vector<std::unique_ptr<ILLMProvider>> providers;
    providers.push_back(std::move(busy));
    FallbackLLMProvider llm(std::move(providers), RetryPolicy{2, 60s});

    EXPECT_EQ(cancelDuringCall(llm).error_kind, LLMErrorKind::Cancelled);
    EXPECT_EQ(seen.calls, 1);
}

// The "server" is a local socket that accepts a connection and never answers,
// reached by pointing libcurl's proxy at it. Nothing leaves this machine.
class SilentServerTest : public ::testing::Test {
protected:
    void SetUp() override {
        server_ = socket(AF_INET, SOCK_STREAM, 0);
        ASSERT_GE(server_, 0);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t size = sizeof(address);
        ASSERT_EQ(bind(server_, reinterpret_cast<sockaddr*>(&address), size), 0);
        ASSERT_EQ(listen(server_, 1), 0);
        ASSERT_EQ(getsockname(server_, reinterpret_cast<sockaddr*>(&address), &size), 0);

        const std::string proxy = "http://127.0.0.1:" + std::to_string(ntohs(address.sin_port));
        setenv("https_proxy", proxy.c_str(), 1);
        setenv("no_proxy", "", 1);
        setenv("NO_PROXY", "", 1);
    }
    void TearDown() override {
        unsetenv("https_proxy");
        close(server_);
    }

    const CurlSession curl_;
    GeminiProvider llm_{"not-a-key", "model", StorySchemaSet{}};
    int server_ = -1;
};

TEST_F(SilentServerTest, CancelStopsARequestInProgress) {
    EXPECT_EQ(cancelDuringCall(llm_).error_kind, LLMErrorKind::Cancelled);
}

TEST_F(SilentServerTest, ARequestEndsWhenTheTimeIsUp) {
    const RequestControl control(300ms);
    const auto started = std::chrono::steady_clock::now();
    EXPECT_EQ(llm_.generate("prompt", GenerationStage::STAGE_1_INTRO, control).error_kind,
              LLMErrorKind::TooSlow);
    EXPECT_LT(std::chrono::steady_clock::now() - started, 5s);
}

TEST(CancelTest, EndsAStoryBeingWritten) {
    AppOptions options = mockOptions();
    options.dummy_delay = 60s;
    AppContext app(options);

    RequestControl control;
    auto story = std::async(std::launch::async, [&app, &control] {
        return app.manager().startStory(app.child().id, app.config().getAllThemes().front().id,
                                        control);
    });
    std::this_thread::sleep_for(100ms);
    control.cancel();

    ASSERT_EQ(story.wait_for(5s), std::future_status::ready);
    const StoryResult result = story.get();
    EXPECT_EQ(result.error, StoryError::Cancelled);
    // Not recorded as a failure
    EXPECT_EQ(app.repository().getStoryById(result.story_id).value.value().status,
              StoryStatus::DRAFT);
}
