#include "fakes.h"

#include <cstdlib>
#include <cstring>

#include "narration/sherpa/sherpa_engine.h"

namespace littletales::narration {
namespace {

namespace fs = std::filesystem;

struct Wav {
    std::uint32_t rate = 0;
    std::size_t samples = 0;
    bool wellFormed = false;
};

Wav readWav(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    char header[44] = {};
    in.read(header, sizeof header);
    Wav wav;
    std::uint32_t data = 0;
    std::memcpy(&wav.rate, header + 24, 4);
    std::memcpy(&data, header + 40, 4);
    wav.samples = data / 2;
    std::error_code error;
    wav.wellFormed = std::memcmp(header, "RIFF", 4) == 0 &&
                     std::memcmp(header + 8, "WAVEfmt ", 8) == 0 &&
                     fs::file_size(path, error) == data + 44;
    return wav;
}

TEST(SherpaEngineTest, AMissingModelGivesAnError) {
    TempFolder folder;
    SherpaEngine engine(folder.path());
    std::string error;
    EXPECT_FALSE(engine.load(2, error));
    EXPECT_NE(error.find("incomplete"), std::string::npos);
    std::vector<SentenceTime> times;
    EXPECT_FALSE(engine.synthesize({"Hi", {}}, {}, folder.path() + "/a.wav", {}, times, error));
}

// With the downloaded voice, named by LITTLETALES_TTS_MODEL
class SherpaEngineModelTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        const char* folder = std::getenv("LITTLETALES_TTS_MODEL");
        if (folder) model_ = folder;
    }
    void SetUp() override {
        if (model_.empty()) GTEST_SKIP() << "Set LITTLETALES_TTS_MODEL to the voice's folder.";
    }
    Wav speak(SherpaEngine& engine, const ChapterText& chapter, VoiceSettings voice) {
        std::string error;
        EXPECT_TRUE(engine.load(2, error)) << error;
        const std::string path = folder_.path() + "/out.wav";
        EXPECT_TRUE(engine.synthesize(chapter, voice, path, {}, times_, error)) << error;
        return readWav(path);
    }
    static inline std::string model_;
    TempFolder folder_;
    std::vector<SentenceTime> times_;  // Of what was spoken last
};

TEST_F(SherpaEngineModelTest, EachToneSpeaksAWellFormedFile) {
    SherpaEngine engine(model_);
    for (int speaker : {2, 3, 6}) {
        const Wav wav = speak(engine, {"The Soft Song", {}}, {speaker, 0.9f, 0.2f, 0.0, 2});
        EXPECT_TRUE(wav.wellFormed);
        EXPECT_EQ(wav.rate, 24000u);
        EXPECT_GT(wav.samples, 12000u) << speaker;
    }
}

TEST_F(SherpaEngineModelTest, SkipsNoWords) {
    SherpaEngine engine(model_);
    ::testing::internal::CaptureStderr();
    const Wav all = speak(engine,
                          {"Arjun", {"\"I am overwhelmed,\" said Arjun. He wanted to help."}},
                          {2, 0.9f, 0.2f, 0.0, 2});
    const std::string log = ::testing::internal::GetCapturedStderr();
    EXPECT_EQ(log.find("OOV"), std::string::npos) << log;
    EXPECT_EQ(log.find("skipped"), std::string::npos) << log;
    EXPECT_GT(all.samples, 3 * 24000u);
}

TEST_F(SherpaEngineModelTest, TitleAndParagraphsAreSpokenWithPauses) {
    SherpaEngine engine(model_);
    const Wav title = speak(engine, {"The Soft Song", {}}, {2, 0.9f, 0.2f, 0.0, 2});
    const Wav both =
        speak(engine, {"The Soft Song", {"The Soft Song"}}, {2, 0.9f, 0.2f, 1.0, 2});
    EXPECT_GT(both.samples, title.samples + 3 * 24000u / 2);  // Two lines and two pauses
}

// The title is spoken whole, so it stands for a paragraph made in one piece
TEST_F(SherpaEngineModelTest, SentenceBySentenceIsAsLongAsTheWholeAndIsTimed) {
    SherpaEngine engine(model_);
    const std::string words =
        "To the left, silver stones led toward a glowing river. \"Will you stay?\" asked "
        "Twinkle. Tanaya yawned happily and was ready for sleep.";
    const Wav whole = speak(engine, {words, {}}, {2, 0.9f, 0.2f, 0.0, 2});
    EXPECT_TRUE(times_.empty());  // A title has none
    const Wav parts = speak(engine, {"", {words}}, {2, 0.9f, 0.2f, 0.0, 2});
    EXPECT_NEAR(parts.samples / 24000.0, whole.samples / 24000.0, 0.3);
    ASSERT_EQ(times_.size(), 3u);
    EXPECT_EQ(times_.front().start, 0);
    for (std::size_t i = 0; i < times_.size(); ++i) {
        EXPECT_EQ(times_[i].sentence, static_cast<int>(i));
        EXPECT_GT(times_[i].end, times_[i].start + 500);
        if (i > 0) EXPECT_EQ(times_[i].start, times_[i - 1].end);
    }
    EXPECT_NEAR(times_.back().end, parts.samples / 24.0, 2);
}

TEST_F(SherpaEngineModelTest, SlowerSpeedTakesLonger) {
    SherpaEngine engine(model_);
    const ChapterText chapter{"He opened his rocket door and hummed a soft song.", {}};
    const Wav quick = speak(engine, chapter, {2, 1.3f, 0.2f, 0.0, 2});
    const Wav slow = speak(engine, chapter, {2, 0.7f, 0.2f, 0.0, 2});
    EXPECT_GT(slow.samples, quick.samples);
}

TEST_F(SherpaEngineModelTest, StopsWhenTold) {
    SherpaEngine engine(model_);
    std::string error;
    ASSERT_TRUE(engine.load(2, error)) << error;
    ChapterText chapter{"A long one", {}};
    for (int i = 0; i < 40; ++i) chapter.paragraphs.push_back("The little star shone brightly.");
    std::stop_source stop;
    std::thread later([&] {
        std::this_thread::sleep_for(std::chrono::seconds(2));
        stop.request_stop();
    });
    const auto began = std::chrono::steady_clock::now();
    const std::string path = folder_.path() + "/out.wav";
    std::vector<SentenceTime> times;
    EXPECT_FALSE(engine.synthesize(chapter, {2, 0.9f, 0.2f, 0.0, 2}, path, stop.get_token(),
                                   times, error));
    later.join();
    EXPECT_LT(std::chrono::steady_clock::now() - began, std::chrono::seconds(10));
    EXPECT_FALSE(fs::exists(path));
}

TEST_F(SherpaEngineModelTest, ADamagedModelGivesAnError) {
    TempFolder broken;
    for (const auto& entry : fs::directory_iterator(model_)) {
        const auto name = entry.path().filename();
        if (name != "model.onnx") {
            fs::create_symlink(fs::absolute(entry.path()), fs::path(broken.path()) / name);
        }
    }
    std::ofstream(broken.path() + "/model.onnx") << "not a model";
    SherpaEngine engine(broken.path());
    std::string error;
    bool loaded = true;
    try {
        loaded = engine.load(2, error);
    } catch (const std::exception&) {
        loaded = false;  // The worker catches this, and fails the story
    }
    EXPECT_FALSE(loaded);
}

}  // namespace
}  // namespace littletales::narration
