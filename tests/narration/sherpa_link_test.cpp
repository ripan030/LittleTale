#include <gtest/gtest.h>
#include <onnxruntime_c_api.h>
#include <sherpa-onnx/c-api/c-api.h>

// A mismatch between the two would otherwise show only when a story is narrated.
TEST(SherpaLinkTest, RunsOnTheOnnxRuntimeItWasBuiltAgainst) {
    EXPECT_STREQ(SherpaOnnxGetVersionStr(), "1.13.8");
    EXPECT_STREQ(OrtGetApiBase()->GetVersionString(), "1.28.2");
}
