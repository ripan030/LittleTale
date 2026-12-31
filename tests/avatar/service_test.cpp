#include <gtest/gtest.h>

#include "fakes.h"

using namespace littletales;
using namespace littletales::avatar;

namespace {

class ServiceTest : public ::testing::Test {
protected:
    ServiceTest() : store(dir.file("avatar")) {
        std::ofstream(dir.file("in.jpg")) << "photo";
        downloader.present = {"anime.onnx", "ink.onnx"};
    }

    AvatarService& start(std::vector<std::pair<std::string, bool>> styles = {{"anime", true}}) {
        std::vector<std::unique_ptr<IAvatarStyle>> made;
        for (const auto& [id, works] : styles) {
            made.push_back(std::make_unique<FakeStyle>(id, works));
        }
        service = std::make_unique<AvatarService>(store, std::move(made), downloader, downloads,
                                                  generation, dir.file("avatar/models"));
        service->setListener([this] { ++changes; });
        return *service;
    }

    void addPhoto(ChildId child = 1) {
        std::string error;
        ASSERT_TRUE(service->setPhoto(child, dir.file("in.jpg"), error)) << error;
    }

    AvatarState state(ChildId child = 1) { return service->status(child).state; }

    TempDir dir;
    FileAvatarStore store;
    FakeDownloader downloader;
    ManualRunner downloads, generation;
    std::unique_ptr<AvatarService> service;
    int changes = 0;
};

TEST_F(ServiceTest, GoesFromNoPhotoToAChosenAvatar) {
    AvatarService& avatars = start();
    EXPECT_EQ(state(), AvatarState::NoPhoto);
    addPhoto();
    EXPECT_EQ(state(), AvatarState::Generating);
    generation.runAll();
    EXPECT_EQ(state(), AvatarState::Suggested);
    EXPECT_EQ(avatars.status(1).suggestions.at(0).label, "The anime");
    EXPECT_TRUE(avatars.chosenPath(1).empty());

    EXPECT_TRUE(avatars.choose(1, "anime"));
    EXPECT_EQ(state(), AvatarState::Chosen);
    EXPECT_FALSE(avatars.chosenPath(1).empty());
    EXPECT_GT(changes, 0);
}

TEST_F(ServiceTest, WaitsForTheModel) {
    downloader.present.clear();
    AvatarService& avatars = start();
    addPhoto();
    EXPECT_EQ(state(), AvatarState::PhotoSaved);
    EXPECT_EQ(avatars.modelState(), ModelState::Missing);

    avatars.downloadModels();
    EXPECT_EQ(avatars.modelState(), ModelState::Downloading);
    downloads.runAll();
    EXPECT_EQ(avatars.modelState(), ModelState::Ready);
    generation.runAll();
    EXPECT_EQ(state(), AvatarState::Suggested);
}

TEST_F(ServiceTest, AFailedDownloadCanBeTriedAgain) {
    downloader.present.clear();
    downloader.fails = true;
    AvatarService& avatars = start();
    avatars.downloadModels();
    downloads.runAll();
    EXPECT_EQ(avatars.modelState(), ModelState::Failed);

    downloader.fails = false;
    avatars.downloadModels();
    downloads.runAll();
    EXPECT_EQ(avatars.modelState(), ModelState::Ready);
    EXPECT_EQ(downloader.downloads, 2);
}

TEST_F(ServiceTest, DropsAResultWhosePhotoHasChanged) {
    AvatarService& avatars = start();
    addPhoto();
    addPhoto();
    EXPECT_EQ(generation.waiting(), 2u);
    generation.runAll();
    EXPECT_EQ(avatars.status(1).suggestions.size(), 1u);
    EXPECT_EQ(state(), AvatarState::Suggested);
}

TEST_F(ServiceTest, DropsAResultWhosePhotoWasDeleted) {
    AvatarService& avatars = start();
    addPhoto();
    avatars.removePhoto(1);
    generation.runAll();
    EXPECT_EQ(state(), AvatarState::NoPhoto);
    EXPECT_TRUE(store.load(1).avatars.empty());
}

TEST_F(ServiceTest, NotNowIsRememberedUntilAskedAgain) {
    AvatarService& avatars = start();
    addPhoto();
    generation.runAll();
    avatars.decline(1);
    EXPECT_EQ(state(), AvatarState::Declined);
    avatars.reconcile({1});
    EXPECT_EQ(state(), AvatarState::Declined);

    avatars.tryAvatar(1);
    EXPECT_EQ(state(), AvatarState::Suggested);
    EXPECT_EQ(generation.waiting(), 0u);  // Already made
}

TEST_F(ServiceTest, UsingNoAvatarKeepsTheFiles) {
    AvatarService& avatars = start();
    addPhoto();
    generation.runAll();
    avatars.choose(1, "anime");
    avatars.decline(1);
    EXPECT_TRUE(avatars.chosenPath(1).empty());
    EXPECT_EQ(avatars.status(1).suggestions.size(), 1u);
}

TEST_F(ServiceTest, SaysWhenNoStyleCanReadThePhoto) {
    AvatarService& avatars = start({{"anime", false}});
    addPhoto();
    generation.runAll();
    EXPECT_EQ(state(), AvatarState::PhotoSaved);
    EXPECT_EQ(avatars.status(1).error, "This picture can't be used.");
}

TEST_F(ServiceTest, OneStyleFailingLeavesTheOther) {
    AvatarService& avatars = start({{"anime", true}, {"ink", false}});
    addPhoto();
    generation.runAll();
    EXPECT_EQ(avatars.status(1).suggestions.size(), 1u);
    EXPECT_TRUE(avatars.status(1).error.empty());
    EXPECT_FALSE(avatars.choose(1, "ink"));
}

TEST_F(ServiceTest, GoesOnAtTheNextStartAndDropsOrphans) {
    start();
    downloader.present.clear();
    addPhoto(1);
    addPhoto(2);
    generation = {};  // Closed before anything was made
    downloader.present = {"anime.onnx"};
    AvatarService& avatars = start();
    avatars.reconcile({1});
    generation.runAll();
    EXPECT_EQ(state(1), AvatarState::Suggested);
    EXPECT_EQ(state(2), AvatarState::NoPhoto);
}

TEST_F(ServiceTest, RemovesEverything) {
    AvatarService& avatars = start();
    addPhoto(1);
    addPhoto(2);
    avatars.removeAll();
    generation.runAll();
    EXPECT_EQ(state(1), AvatarState::NoPhoto);
    EXPECT_EQ(state(2), AvatarState::NoPhoto);
}

TEST_F(ServiceTest, ShuttingDownCancelsTheDownload) {
    downloader.present.clear();
    AvatarService& avatars = start();
    avatars.downloadModels();
    avatars.shutdown();
    downloads.runAll();
    EXPECT_EQ(avatars.modelState(), ModelState::Failed);
}

TEST_F(ServiceTest, ANewFrameMakesTheChosenAvatarAgain) {
    AvatarService& avatars = start();
    addPhoto();
    generation.runAll();
    avatars.choose(1, "anime");

    avatars.setFrame(1, {0.4, 0.2, 2});
    EXPECT_EQ(state(), AvatarState::Generating);
    EXPECT_TRUE(avatars.chosenPath(1).empty());  // The old one is gone
    EXPECT_EQ(store.load(1).chosen, "anime");
    generation.runAll();
    EXPECT_EQ(state(), AvatarState::Chosen);
    EXPECT_EQ(avatars.status(1).frame, (Frame{0.4, 0.2, 2}));

    avatars.setFrame(1, {0.4, 0.2, 2});  // The same: nothing to do
    EXPECT_EQ(generation.waiting(), 0u);
}

TEST_F(ServiceTest, ANewFrameDropsWhatWasBeingMadeWithTheOldOne) {
    AvatarService& avatars = start();
    addPhoto();
    avatars.setFrame(1, {0.5, 0.3, 1.5});
    EXPECT_EQ(generation.waiting(), 2u);
    generation.runAll();
    EXPECT_EQ(avatars.status(1).suggestions.size(), 1u);
}

TEST_F(ServiceTest, ANewFrameAsksForNoAvatarAfterNotNow) {
    AvatarService& avatars = start();
    addPhoto();
    generation.runAll();
    avatars.decline(1);
    avatars.setFrame(1, {0.5, 0.3, 1.5});
    EXPECT_EQ(generation.waiting(), 0u);
    EXPECT_EQ(state(), AvatarState::Declined);
}

TEST(FrameTest, IsTheMiddleSquareUnlessMovedAndStaysInsideThePhoto) {
    const auto square = [](const Frame& frame) {
        const Square s = squareOf(frame, 100, 200);
        return std::vector<int>{s.left, s.top, s.side};
    };
    EXPECT_EQ(square({}), (std::vector<int>{0, 50, 100}));
    EXPECT_EQ(square({0.5, 0, 1}), (std::vector<int>{0, 0, 100}));
    EXPECT_EQ(square({1, 1, 2}), (std::vector<int>{50, 150, 50}));
    EXPECT_EQ(square({NAN, -3, 100}), (std::vector<int>{30, 0, 40}));
}

}  // namespace
