#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include "avatar/anime_style.h"
#include "avatar/drawn_style.h"
#include "avatar/ghibli_style.h"
#include "avatar/jp_face_style.h"
#include "avatar/toon_style.h"
#include "temp_dir.h"

using namespace littletales;
using namespace littletales::avatar;
namespace fs = std::filesystem;

namespace {

// AVATAR_TEST_MODEL, or where the test tool's instructions put the model
std::string realModel() {
    if (const char* set = std::getenv("AVATAR_TEST_MODEL")) return set;
    const char* home = std::getenv("HOME");
    return std::string(home ? home : "") + "/anime-test/models/face_paint_512_v2.onnx";
}

// AVATAR_TEST_GHIBLI, or the copy the app downloaded
std::string realGhibliModel() {
    if (const char* set = std::getenv("AVATAR_TEST_GHIBLI")) return set;
    const char* home = std::getenv("HOME");
    return std::string(home ? home : "") + "/.local/share/littletales/avatar/models/" +
           GhibliStyle().model().file;
}

// AVATAR_TEST_JP, or the copy the app downloaded
std::string realJpModel() {
    if (const char* set = std::getenv("AVATAR_TEST_JP")) return set;
    const char* home = std::getenv("HOME");
    return std::string(home ? home : "") + "/.local/share/littletales/avatar/models/" +
           JpFaceStyle().model().file;
}

// AVATAR_TEST_DRAWN, or the copy the app downloaded
std::string realDrawnModel() {
    if (const char* set = std::getenv("AVATAR_TEST_DRAWN")) return set;
    const char* home = std::getenv("HOME");
    return std::string(home ? home : "") + "/.local/share/littletales/avatar/models/" +
           DrawnStyle().model().file;
}

// AVATAR_TEST_TOON, or the copy the app downloaded
std::string realToonModel() {
    if (const char* set = std::getenv("AVATAR_TEST_TOON")) return set;
    const char* home = std::getenv("HOME");
    return std::string(home ? home : "") + "/.local/share/littletales/avatar/models/" +
           ToonStyle().model().file;
}

class AnimeStyleTest : public ::testing::Test {
protected:
    // A drawn picture, wider than it is high
    std::string picture() {
        cv::Mat image(600, 800, CV_8UC3, cv::Scalar(200, 180, 160));
        cv::circle(image, {400, 300}, 180, cv::Scalar(120, 160, 220), cv::FILLED);
        const std::string path = dir.file("photo.jpg");
        cv::imwrite(path, image);
        return path;
    }

    TempDir dir;
    AnimeStyle style;
    std::string error;
};

TEST_F(AnimeStyleTest, SaysWhenThePhotoIsMissingOrDamaged) {
    std::ofstream(dir.file("bad.jpg")) << "not a picture";
    for (const std::string& photo : {dir.file("none.jpg"), dir.file("bad.jpg")}) {
        EXPECT_FALSE(style.generate(dir.file("m.onnx"), photo, {}, dir.file("out.png"), error));
        EXPECT_FALSE(error.empty());
        EXPECT_FALSE(fs::exists(dir.file("out.png")));
    }
}

TEST_F(AnimeStyleTest, SaysWhenTheModelIsMissingOrDamaged) {
    std::ofstream(dir.file("bad.onnx")) << "not a model";
    for (const std::string& model : {dir.file("none.onnx"), dir.file("bad.onnx")}) {
        EXPECT_FALSE(style.generate(model, picture(), {}, dir.file("out.png"), error));
        EXPECT_FALSE(error.empty());
    }
}

TEST_F(AnimeStyleTest, ConvertsAPictureWithTheRealModel) {
    if (!fs::exists(realModel())) GTEST_SKIP() << "No model at " << realModel();
    ASSERT_TRUE(style.generate(realModel(), picture(), {}, dir.file("out.png"), error)) << error;
    const cv::Mat out = cv::imread(dir.file("out.png"));
    EXPECT_EQ(out.cols, 512);
    EXPECT_EQ(out.rows, 512);
}

TEST_F(AnimeStyleTest, GhibliSaysWhenThePhotoOrModelIsMissing) {
    GhibliStyle ghibli;
    for (const std::string& photo : {dir.file("none.jpg"), picture()}) {
        EXPECT_FALSE(ghibli.generate(dir.file("none.onnx"), photo, {}, dir.file("out.png"), error));
        EXPECT_FALSE(error.empty());
        EXPECT_FALSE(fs::exists(dir.file("out.png")));
    }
}

TEST_F(AnimeStyleTest, GhibliConvertsAPictureWithTheRealModel) {
    if (!fs::exists(realGhibliModel())) GTEST_SKIP() << "No model at " << realGhibliModel();
    GhibliStyle ghibli;
    ASSERT_TRUE(ghibli.generate(realGhibliModel(), picture(), {}, dir.file("out.png"), error))
        << error;
    const cv::Mat out = cv::imread(dir.file("out.png"));
    EXPECT_EQ(out.cols, 512);
    EXPECT_EQ(out.rows, 512);
    // The drawing's own colours, so the channels are the right way round
    const cv::Vec3b corner = out.at<cv::Vec3b>(20, 20);
    EXPECT_GT(corner[0], corner[2]);
}

TEST_F(AnimeStyleTest, JpFaceConvertsAPictureWithTheRealModel) {
    if (!fs::exists(realJpModel())) GTEST_SKIP() << "No model at " << realJpModel();
    JpFaceStyle jp;
    ASSERT_TRUE(jp.generate(realJpModel(), picture(), {}, dir.file("out.png"), error)) << error;
    const cv::Mat out = cv::imread(dir.file("out.png"));
    EXPECT_EQ(out.cols, 512);
    EXPECT_EQ(out.rows, 512);
}

TEST_F(AnimeStyleTest, DrawnConvertsAPictureWithTheRealModel) {
    if (!fs::exists(realDrawnModel())) GTEST_SKIP() << "No model at " << realDrawnModel();
    DrawnStyle drawn;
    ASSERT_TRUE(drawn.generate(realDrawnModel(), picture(), {}, dir.file("out.png"), error))
        << error;
    const cv::Mat out = cv::imread(dir.file("out.png"));
    EXPECT_EQ(out.cols, 512);
    EXPECT_EQ(out.rows, 512);
    // The drawing's own colours, so the channels are the right way round
    const cv::Vec3b corner = out.at<cv::Vec3b>(20, 20);
    EXPECT_GT(corner[0], corner[2]);
}

TEST_F(AnimeStyleTest, ToonConvertsAPictureWithTheRealModel) {
    if (!fs::exists(realToonModel())) GTEST_SKIP() << "No model at " << realToonModel();
    ToonStyle toon;
    ASSERT_TRUE(toon.generate(realToonModel(), picture(), {}, dir.file("out.png"), error))
        << error;
    const cv::Mat out = cv::imread(dir.file("out.png"));
    EXPECT_EQ(out.cols, 512);
    EXPECT_EQ(out.rows, 512);
    // The drawing's own colours, so the channels are the right way round
    const cv::Vec3b corner = out.at<cv::Vec3b>(20, 20);
    EXPECT_GT(corner[0], corner[2]);
}

}  // namespace
