#include <gtest/gtest.h>

#include <sstream>

#include "llm/dummy_llm_provider.h"
#include "llm/logging_llm_provider.h"

using namespace littletales;

TEST(LoggingProvider, LogsThePromptAndReplyAndPassesThemThrough) {
    auto out = std::make_unique<std::ostringstream>();
    const std::ostringstream* log = out.get();
    LoggingLLMProvider llm(std::make_unique<DummyLLMProvider>(), std::move(out));

    const std::string prompt = "First line\n\nSecond \"line\"";
    const LLMResponse response = llm.generate(prompt, GenerationStage::STAGE_1_INTRO);

    EXPECT_TRUE(response.success);
    EXPECT_NE(log->str().find(prompt), std::string::npos);
    EXPECT_NE(log->str().find(response.raw_json_text), std::string::npos);
    EXPECT_EQ(llm.modelName(), "dummy-mock-v1");
}

TEST(LoggingProvider, LogsWhyACallFailed) {
    auto out = std::make_unique<std::ostringstream>();
    const std::ostringstream* log = out.get();
    LoggingLLMProvider llm(std::make_unique<DummyLLMProvider>(), std::move(out));

    RequestControl control;
    control.cancel();  // Must reach the wrapped provider
    const LLMResponse response =
        llm.generate("prompt", GenerationStage::STAGE_2_CONTINUATION, control);

    EXPECT_EQ(response.error_kind, LLMErrorKind::Cancelled);
    EXPECT_NE(log->str().find("FAILED: Cancelled."), std::string::npos);
}
