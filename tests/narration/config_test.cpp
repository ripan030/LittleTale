#include "fakes.h"

namespace littletales::narration {
namespace {

std::string fileWith(const TempFolder& folder, const std::string& content) {
    const std::string path = folder.path() + "/narration.json";
    std::ofstream(path) << content;
    return path;
}

TEST(NarrationConfigTest, TheShippedFileHasTheAgreedDefaults) {
    std::string error;
    const auto config = loadConfig(PROJECT_ROOT_DIR "/config/narration.json", error);
    ASSERT_TRUE(config) << error;
    EXPECT_EQ(config->defaultTone, "cheerful");
    ASSERT_EQ(config->tones.size(), 3u);
    EXPECT_EQ(config->tone("cheerful")->speakerId, 2);
    EXPECT_EQ(config->tone("warm")->speakerId, 3);
    EXPECT_EQ(config->tone("bedtime")->speakerId, 6);
    EXPECT_FLOAT_EQ(config->speed, 0.9f);
    EXPECT_FLOAT_EQ(config->silenceScale, 0.2f);
    EXPECT_DOUBLE_EQ(config->paragraphPause, 0.4);
}

TEST(NarrationConfigTest, AMissingOrDamagedFileGivesAReason) {
    TempFolder folder;
    for (const std::string& content :
         {std::string("{"), std::string(R"({"default_tone":"x","tones":[]})"),
          std::string(R"({"default_tone":"a","speed":9,
                          "tones":[{"id":"a","label":"A","speaker_id":1}]})")}) {
        std::string error;
        EXPECT_FALSE(loadConfig(fileWith(folder, content), error)) << content;
        EXPECT_FALSE(error.empty());
    }
    std::string error;
    EXPECT_FALSE(loadConfig(folder.path() + "/none.json", error));
    EXPECT_FALSE(error.empty());
}

}  // namespace
}  // namespace littletales::narration
