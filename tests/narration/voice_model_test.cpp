#include "fakes.h"

#include <cstdlib>
#include <sstream>

#include "narration/voice_model.h"

namespace littletales::narration {
namespace {

namespace fs = std::filesystem;

// Stands in for SHA-256: enough to tell one file from another
std::string digest(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    return std::to_string(std::hash<std::string>{}(content.str()));
}

class DownloadedVoiceTest : public ::testing::Test {
protected:
    void SetUp() override {
        fs::create_directories(source.path() + "/voice");
        std::ofstream(source.path() + "/voice/model.onnx") << "weights";
        archive = source.path() + "/voice.tar.bz2";
        const std::string command = "tar -cjf " + archive + " -C " + source.path() + " voice";
        ASSERT_EQ(std::system(command.c_str()), 0);
    }
    VoiceSpec spec() {
        return {"file://" + archive, fs::file_size(archive), digest(archive), "voice", 1};
    }
    bool download(DownloadedVoice& voice) {
        percents.clear();
        return voice.download([&](int p) { percents.push_back(p); }, stop.get_token(), error);
    }
    void expectNothingInstalled(DownloadedVoice& voice) {
        EXPECT_FALSE(voice.installed());
        EXPECT_FALSE(fs::exists(voice.path()));
        EXPECT_FALSE(fs::exists(target.path() + "/voice.part"));
        EXPECT_FALSE(fs::exists(target.path() + "/unpacking"));
        EXPECT_FALSE(error.empty());
    }

    TempFolder source, target;
    std::string archive, error;
    std::vector<int> percents;
    std::stop_source stop;
};

TEST_F(DownloadedVoiceTest, InstallsAGoodArchiveAndReportsProgress) {
    DownloadedVoice voice(target.path(), spec(), digest, true);
    EXPECT_FALSE(voice.installed());
    ASSERT_TRUE(download(voice)) << error;
    EXPECT_TRUE(voice.installed());
    EXPECT_TRUE(fs::exists(voice.path() + "/model.onnx"));
    EXPECT_FALSE(fs::exists(target.path() + "/voice.part"));
    ASSERT_FALSE(percents.empty());
    EXPECT_EQ(percents.back(), 100);
}

TEST_F(DownloadedVoiceTest, AWrongChecksumLeavesNothing) {
    VoiceSpec wrong = spec();
    wrong.sha256 = "1";
    DownloadedVoice voice(target.path(), wrong, digest, true);
    EXPECT_FALSE(download(voice));
    expectNothingInstalled(voice);
}

TEST_F(DownloadedVoiceTest, ADamagedArchiveLeavesNothing) {
    std::ofstream(archive, std::ios::trunc) << "not an archive";
    DownloadedVoice voice(target.path(), spec(), digest, true);
    EXPECT_FALSE(download(voice));
    expectNothingInstalled(voice);
}

TEST_F(DownloadedVoiceTest, ACancelledDownloadCanBeTriedAgain) {
    DownloadedVoice voice(target.path(), spec(), digest, true);
    stop.request_stop();
    EXPECT_FALSE(download(voice));
    expectNothingInstalled(voice);
    stop = {};
    EXPECT_TRUE(download(voice)) << error;
}

TEST_F(DownloadedVoiceTest, AHalfUnpackedFolderIsNotInstalled) {
    DownloadedVoice voice(target.path(), spec(), digest, true);
    fs::create_directories(voice.path());
    std::ofstream(voice.path() + "/model.onnx") << "wei";
    EXPECT_FALSE(voice.installed());
    ASSERT_TRUE(download(voice)) << error;
    EXPECT_EQ(fs::file_size(voice.path() + "/model.onnx"), 7u);
}

TEST_F(DownloadedVoiceTest, TooLittleDiskSpaceIsSaidSo) {
    VoiceSpec large = spec();
    large.spaceNeeded = std::numeric_limits<std::uint64_t>::max();
    DownloadedVoice voice(target.path(), large, digest, true);
    EXPECT_FALSE(download(voice));
    EXPECT_NE(error.find("disk space"), std::string::npos);
}

TEST_F(DownloadedVoiceTest, LocalFilesAreRefusedUnlessAllowed) {
    DownloadedVoice voice(target.path(), spec(), digest);
    EXPECT_FALSE(download(voice));
    expectNothingInstalled(voice);
}

}  // namespace
}  // namespace littletales::narration
