#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>

#include "avatar/curl_model_downloader.h"
#include "llm/curl_session.h"
#include "temp_dir.h"

using namespace littletales;
using namespace littletales::avatar;
namespace fs = std::filesystem;

namespace {

// Stands in for SHA-256: the file's text itself
std::string contents(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

class DownloaderTest : public ::testing::Test {
protected:
    DownloaderTest() { std::ofstream(dir.file("source")) << "model"; }

    ModelSpec spec() { return {"m.onnx", "file://" + dir.file("source"), "model", 5}; }
    bool fetch(const ModelSpec& model) {
        return downloader.download(model, folder, cancel, error);
    }
    bool nothingLeft() {
        return !fs::exists(folder + "/m.onnx") && !fs::exists(folder + "/m.onnx.part");
    }

    const CurlSession curl;
    TempDir dir;
    const std::string folder = dir.file("models");
    CurlModelDownloader downloader{contents, true};
    std::atomic<bool> cancel{false};
    std::string error;
};

TEST_F(DownloaderTest, InstallsACheckedFile) {
    EXPECT_FALSE(downloader.installed(spec(), folder));
    ASSERT_TRUE(fetch(spec())) << error;
    EXPECT_TRUE(downloader.installed(spec(), folder));
    EXPECT_EQ(contents(folder + "/m.onnx"), "model");
    EXPECT_FALSE(fs::exists(folder + "/m.onnx.part"));
}

TEST_F(DownloaderTest, RejectsAWrongChecksum) {
    ModelSpec wrong = spec();
    wrong.sha256 = "other";
    EXPECT_FALSE(fetch(wrong));
    EXPECT_TRUE(nothingLeft());
    EXPECT_FALSE(error.empty());
}

TEST_F(DownloaderTest, RejectsAWrongSize) {
    for (const std::uint64_t bytes : {4u, 6u}) {
        ModelSpec wrong = spec();
        wrong.bytes = bytes;
        EXPECT_FALSE(fetch(wrong)) << bytes;
        EXPECT_TRUE(nothingLeft()) << bytes;
    }
}

TEST_F(DownloaderTest, FailsWithoutASource) {
    ModelSpec missing = spec();
    missing.url = "file://" + dir.file("no-such");
    EXPECT_FALSE(fetch(missing));
    EXPECT_TRUE(nothingLeft());
}

TEST_F(DownloaderTest, StopsWhenCancelled) {
    cancel = true;
    EXPECT_FALSE(fetch(spec()));
    EXPECT_TRUE(nothingLeft());
}

TEST_F(DownloaderTest, DoesNotDownloadWhatIsThere) {
    ASSERT_TRUE(fetch(spec())) << error;
    fs::remove(dir.file("source"));
    EXPECT_TRUE(fetch(spec())) << error;
}

TEST_F(DownloaderTest, RefusesLocalFilesUnlessAllowed) {
    CurlModelDownloader strict{contents};
    EXPECT_FALSE(strict.download(spec(), folder, cancel, error));
    EXPECT_TRUE(nothingLeft());
}

}  // namespace
