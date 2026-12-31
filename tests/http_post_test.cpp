#include <gtest/gtest.h>
#include "llm/curl_session.h"
#include "llm/gemini_provider.h"
#include "llm/http_post.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdlib>
#include <future>
#include <stdexcept>
#include <thread>

using namespace littletales;
using namespace std::chrono_literals;

namespace {

// Answers one request on this machine, then hangs up. With an empty reply it
// never answers, and waits for the caller to hang up.
class LocalServer {
public:
    explicit LocalServer(std::string reply) : reply_(std::move(reply)) {
        listener_ = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // Port 0: any free one
        socklen_t size = sizeof address;
        auto* any = reinterpret_cast<sockaddr*>(&address);
        if (listener_ < 0 || bind(listener_, any, size) != 0 || listen(listener_, 1) != 0 ||
            getsockname(listener_, any, &size) != 0) {
            throw std::runtime_error("Cannot start the local server");
        }
        url_ = "http://127.0.0.1:" + std::to_string(ntohs(address.sin_port)) + "/";
        thread_ = std::thread([this] { serve(); });
    }
    ~LocalServer() { stop(); }

    const std::string& url() const { return url_; }

    // The whole request as received. Ends the server.
    const std::string& request() {
        stop();
        return request_;
    }

private:
    void stop() {
        if (!thread_.joinable()) return;
        shutdown(listener_, SHUT_RDWR);  // Wakes accept() if nobody called
        thread_.join();
        close(listener_);
    }

    bool complete() const {
        const auto end = request_.find("\r\n\r\n");
        const auto length = request_.find("Content-Length: ");
        return end != std::string::npos && length < end &&
               request_.size() >= end + 4 + std::stoul(request_.substr(length + 16));
    }

    void serve() {
        const int client = accept(listener_, nullptr, nullptr);
        if (client < 0) return;
        char buffer[4096];
        while (reply_.empty() || !complete()) {
            const auto got = recv(client, buffer, sizeof buffer, 0);
            if (got <= 0) break;
            request_.append(buffer, static_cast<std::size_t>(got));
        }
        send(client, reply_.data(), reply_.size(), MSG_NOSIGNAL);
        close(client);
    }

    const std::string reply_;
    std::string url_;
    std::string request_;
    int listener_ = -1;
    std::thread thread_;
};

std::string http(const std::string& status, const std::string& body) {
    return "HTTP/1.1 " + status + "\r\nContent-Length: " + std::to_string(body.size()) +
           "\r\nConnection: close\r\n\r\n" + body;
}

class HttpPostTest : public ::testing::Test {
protected:
    // A proxy set on this machine must not get in the way
    void SetUp() override { setenv("no_proxy", "127.0.0.1", 1); }
    void TearDown() override { unsetenv("no_proxy"); }

    const CurlSession curl_;
};

}  // namespace

TEST_F(HttpPostTest, SendsTheJsonAndTheKeyAndReturnsTheReply) {
    LocalServer server(http("200 OK", R"({"answer":1})"));
    const HttpReply reply = postJson(server.url() + "ask", "a-key", R"({"question":1})", 5s);

    EXPECT_EQ(reply.error, LLMErrorKind::None) << reply.message;
    EXPECT_EQ(reply.status, 200);
    EXPECT_EQ(reply.body, R"({"answer":1})");

    const std::string& sent = server.request();
    EXPECT_EQ(sent.rfind("POST /ask HTTP/1.1\r\n", 0), 0u) << sent;
    EXPECT_NE(sent.find("Content-Type: application/json\r\n"), std::string::npos);
    EXPECT_NE(sent.find("x-goog-api-key: a-key\r\n"), std::string::npos);
    EXPECT_NE(sent.find("\r\n\r\n{\"question\":1}"), std::string::npos);
}

TEST_F(HttpPostTest, AnHttpErrorSaysWhyInBrief) {
    LocalServer server(http("503 Service Unavailable", "overloaded" + std::string(1000, '.')));
    const HttpReply reply = postJson(server.url(), "a-key", "{}", 5s);

    EXPECT_EQ(reply.error, LLMErrorKind::Transient);
    EXPECT_EQ(reply.status, 503);
    EXPECT_EQ(reply.message.rfind("HTTP 503: overloaded", 0), 0u) << reply.message;
    EXPECT_LT(reply.message.size(), 400u);
    EXPECT_EQ(reply.message.find("a-key"), std::string::npos);
}

TEST_F(HttpPostTest, ARejectedKeyIsFoundHoweverLongTheReply) {
    LocalServer server(http("400 Bad Request", std::string(1000, ' ') + "API_KEY_INVALID"));
    EXPECT_EQ(postJson(server.url(), "a-key", "{}", 5s).error, LLMErrorKind::KeyRejected);
}

TEST_F(HttpPostTest, NoServerMeansOffline) {
    std::string url;
    {
        LocalServer gone("unused");
        url = gone.url();
    }
    const HttpReply reply = postJson(url, "a-key", "{}", 5s);
    EXPECT_EQ(reply.error, LLMErrorKind::Offline);
    EXPECT_EQ(reply.message.rfind("Network error: ", 0), 0u) << reply.message;
}

TEST_F(HttpPostTest, GivesUpAfterItsOwnTimeout) {
    LocalServer silent("");
    const auto started = std::chrono::steady_clock::now();
    EXPECT_EQ(postJson(silent.url(), "a-key", "{}", 200ms).error, LLMErrorKind::TooSlow);
    EXPECT_LT(std::chrono::steady_clock::now() - started, 5s);
}

TEST_F(HttpPostTest, GivesUpWhenTheCallersTimeIsUp) {
    LocalServer silent("");
    const RequestControl control(200ms);
    const auto started = std::chrono::steady_clock::now();
    EXPECT_EQ(postJson(silent.url(), "a-key", "{}", 60s, control).error, LLMErrorKind::TooSlow);
    EXPECT_LT(std::chrono::steady_clock::now() - started, 5s);
}

TEST_F(HttpPostTest, CancelStopsARequestInProgress) {
    LocalServer silent("");
    RequestControl control;
    auto call = std::async(std::launch::async, [&] {
        return postJson(silent.url(), "a-key", "{}", 60s, control);
    });
    std::this_thread::sleep_for(100ms);
    control.cancel();
    ASSERT_EQ(call.wait_for(5s), std::future_status::ready);
    EXPECT_EQ(call.get().error, LLMErrorKind::Cancelled);
}

TEST_F(HttpPostTest, SendsNothingOnceCancelled) {
    LocalServer server(http("200 OK", "{}"));
    RequestControl control;
    control.cancel();
    EXPECT_EQ(postJson(server.url(), "a-key", "{}", 5s, control).error, LLMErrorKind::Cancelled);
    EXPECT_EQ(server.request(), "");
}

TEST_F(HttpPostTest, TheWriterSendsThePromptAndReadsTheStory) {
    LocalServer server(http("200 OK", R"({"candidates":[{"content":{"parts":[{"text":"{}"}]}}],
        "usageMetadata":{"promptTokenCount":7,"cachedContentTokenCount":2,
        "candidatesTokenCount":9,"thoughtsTokenCount":4}})"));
    GeminiProvider llm("a-key", "some-model", {{{"stage", 1}}, {{"stage", 2}}}, server.url());
    const LLMResponse response = llm.generate("Tell a story", GenerationStage::STAGE_2_CONTINUATION);

    EXPECT_TRUE(response.success) << response.error_message;
    EXPECT_EQ(response.raw_json_text, "{}");
    EXPECT_EQ(response.model_name, "some-model");
    ASSERT_EQ(response.usage.size(), 1u);
    EXPECT_EQ(response.usage[0].model, "some-model");
    EXPECT_EQ(response.usage[0].input_tokens, 7);
    EXPECT_EQ(response.usage[0].cached_tokens, 2);
    EXPECT_EQ(response.usage[0].output_tokens, 9);
    EXPECT_EQ(response.usage[0].thought_tokens, 4);

    const std::string& sent = server.request();
    EXPECT_EQ(sent.rfind("POST /models/some-model:generateContent ", 0), 0u) << sent;
    const auto body = nlohmann::json::parse(sent.substr(sent.find("\r\n\r\n") + 4));
    EXPECT_EQ(body["contents"][0]["parts"][0]["text"], "Tell a story");
    EXPECT_EQ(body["generationConfig"]["responseSchema"]["stage"], 2);
    EXPECT_EQ(body["safetySettings"].size(), 4u);
}

TEST_F(HttpPostTest, ABlockedReplyStillCountsItsTokens) {
    LocalServer server(http("200 OK", R"({"usageMetadata":{"promptTokenCount":7}})"));
    GeminiProvider llm("a-key", "some-model", {}, server.url());
    const LLMResponse response = llm.generate("prompt", GenerationStage::STAGE_1_INTRO);

    EXPECT_EQ(response.error_kind, LLMErrorKind::Blocked);
    ASSERT_EQ(response.usage.size(), 1u);
    EXPECT_EQ(response.usage[0].input_tokens, 7);
}

TEST_F(HttpPostTest, TheWriterReportsAnHttpError) {
    LocalServer server(http("429 Too Many Requests", "quota"));
    GeminiProvider llm("a-key", "some-model", {}, server.url());
    const LLMResponse response = llm.generate("prompt", GenerationStage::STAGE_1_INTRO);

    EXPECT_FALSE(response.success);
    EXPECT_EQ(response.error_kind, LLMErrorKind::RateLimited);
    EXPECT_EQ(response.error_message, "HTTP 429: quota");
    EXPECT_EQ(response.model_name, "some-model");
}
