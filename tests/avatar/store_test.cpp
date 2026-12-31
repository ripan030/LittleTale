#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>

#include "avatar/file_avatar_store.h"
#include "temp_dir.h"

using namespace littletales;
using namespace littletales::avatar;
namespace fs = std::filesystem;

namespace {

void write(const std::string& path, const std::string& text) {
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

std::string read(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

class StoreTest : public ::testing::Test {
protected:
    StoreTest() : store(dir.file("avatar")) { write(dir.file("in.JPG"), "bytes\0of a photo"); }

    void addPhoto(ChildId child) {
        std::string error;
        ASSERT_TRUE(store.setPhoto(child, dir.file("in.JPG"), error)) << error;
    }

    void addAvatar(ChildId child, const std::string& style) {
        const std::string pending = store.pendingPath(child, style);
        write(pending, style);
        ASSERT_TRUE(store.keepAvatar(child, style, pending));
    }

    TempDir dir;
    FileAvatarStore store;
};

TEST_F(StoreTest, NothingIsKeptAtFirst) {
    EXPECT_TRUE(store.load(1).photo.empty());
    EXPECT_TRUE(store.photoPath(1).empty());
}

TEST_F(StoreTest, KeepsThePhotoByteForByte) {
    addPhoto(1);
    EXPECT_EQ(store.load(1).photo, "photo.jpg");
    EXPECT_EQ(read(store.photoPath(1)), read(dir.file("in.JPG")));
}

TEST_F(StoreTest, KeepsAvatarsAndTheChoiceForTheNextRun) {
    addPhoto(1);
    addAvatar(1, "anime");
    ASSERT_TRUE(store.setChoice(1, "anime", false));

    const ChildRecord record = FileAvatarStore(dir.file("avatar")).load(1);
    EXPECT_EQ(record.avatars, std::vector<std::string>{"anime"});
    EXPECT_EQ(record.chosen, "anime");
    EXPECT_FALSE(record.declined);
}

TEST_F(StoreTest, ANewPhotoForgetsWhatWasMadeFromTheOldOne) {
    addPhoto(1);
    addAvatar(1, "anime");
    store.setChoice(1, "anime", true);
    addPhoto(1);

    const ChildRecord record = store.load(1);
    EXPECT_TRUE(record.avatars.empty());
    EXPECT_TRUE(record.chosen.empty());
    EXPECT_FALSE(record.declined);
    EXPECT_FALSE(fs::exists(store.avatarPath(1, "anime")));
}

TEST_F(StoreTest, AMissingSourceLeavesTheEarlierPhoto) {
    addPhoto(1);
    std::string error;
    EXPECT_FALSE(store.setPhoto(1, dir.file("no-such.jpg"), error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(store.photoPath(1).empty());
}

TEST_F(StoreTest, TheStoredPhotoCanBeItsOwnSource) {
    addPhoto(1);
    std::string error;
    ASSERT_TRUE(store.setPhoto(1, store.photoPath(1), error)) << error;
    EXPECT_EQ(read(store.photoPath(1)), read(dir.file("in.JPG")));
}

TEST_F(StoreTest, RefusesAStyleThatIsNoFileName) {
    addPhoto(1);
    write(dir.file("out.png"), "x");
    EXPECT_FALSE(store.keepAvatar(1, "../escape", dir.file("out.png")));
}

TEST_F(StoreTest, RemovesOneChildOrEveryChildButNotTheModels) {
    write(dir.file("avatar/models/m.onnx"), "model");
    addPhoto(1);
    addPhoto(2);
    store.removeChild(1);
    EXPECT_TRUE(store.photoPath(1).empty());
    EXPECT_FALSE(store.photoPath(2).empty());
    store.removeAll();
    EXPECT_TRUE(store.photoPath(2).empty());
    EXPECT_TRUE(fs::exists(dir.file("avatar/models/m.onnx")));
}

TEST_F(StoreTest, RemovesFoldersThatHaveNoProfile) {
    addPhoto(1);
    addPhoto(2);
    store.removeOrphans({2});
    EXPECT_TRUE(store.photoPath(1).empty());
    EXPECT_FALSE(store.photoPath(2).empty());
}

TEST_F(StoreTest, ADamagedStateFileKeepsThePhoto) {
    addPhoto(1);
    write(dir.file("avatar/children/1/state.json"), "{not json");
    EXPECT_EQ(store.load(1).photo, "photo.jpg");
    EXPECT_TRUE(store.load(1).avatars.empty());
}

TEST_F(StoreTest, KeepsTheFrameAndReadsAFileWithoutOne) {
    std::string error;
    ASSERT_TRUE(store.setPhoto(1, dir.file("in.JPG"), error)) << error;
    EXPECT_TRUE(store.setFrame(1, {0.25, 0.75, 2}));
    EXPECT_EQ(store.load(1).frame, (Frame{0.25, 0.75, 2}));

    std::ofstream(dir.file("avatar/children/1/state.json"))
        << R"({"photo":"photo.jpg","avatars":[],"chosen":"","declined":true})";
    EXPECT_EQ(store.load(1).frame, Frame{});
    EXPECT_TRUE(store.load(1).declined);
    EXPECT_FALSE(store.setFrame(2, {}));  // No photo
}

}  // namespace
