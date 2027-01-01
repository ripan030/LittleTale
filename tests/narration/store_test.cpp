#include "fakes.h"

namespace littletales::narration {
namespace {

namespace fs = std::filesystem;

Record record(StoryId id) {
    Record r;
    r.storyId = id;
    r.childId = 3;
    r.tone = "bedtime";
    r.voice = {6, 0.9f, 0.2f, 0.4, 2};
    r.state = JobState::Ready;
    r.job = "j1-1";
    r.chapters = 2;
    r.order = 7;
    return r;
}

TEST(NarrationStoreTest, KeepsRecordsAndText) {
    TempFolder folder;
    FileNarrationStore store(folder.path());
    ASSERT_TRUE(store.save(record(5)));
    ASSERT_TRUE(store.saveText(5, story(5).chapters));
    const auto back = store.load(5);
    ASSERT_TRUE(back);
    EXPECT_EQ(back->childId, 3);
    EXPECT_EQ(back->voice.speakerId, 6);
    EXPECT_EQ(back->state, JobState::Ready);
    EXPECT_EQ(back->order, 7u);
    ASSERT_EQ(store.loadText(5)->size(), 2u);
    EXPECT_EQ((*store.loadText(5))[1].paragraphs.front(), "Two.");
}

TEST(NarrationStoreTest, AudioNeedsEveryChapter) {
    TempFolder folder;
    FileNarrationStore store(folder.path());
    const Record r = record(5);
    store.makeJobFolder(5, r.job);
    std::ofstream(store.chapterPath(5, r.job, 1)) << "x";
    EXPECT_FALSE(store.hasAudio(r));
    std::ofstream(store.chapterPath(5, r.job, 2)) << "x";
    EXPECT_TRUE(store.hasAudio(r));
}

TEST(NarrationStoreTest, RemovesOrphansAndDamagedRecords) {
    TempFolder folder;
    FileNarrationStore store(folder.path());
    store.save(record(5));
    store.makeJobFolder(5, "j1-1");
    store.makeJobFolder(5, "old");
    store.makeJobFolder(6, "j2");  // No record
    store.save(record(8));
    std::ofstream(folder.path() + "/stories/8/record.json") << "not json";
    fs::create_directories(folder.path() + "/model");
    store.removeOrphans();
    EXPECT_TRUE(fs::exists(folder.path() + "/stories/5/j1-1"));
    EXPECT_FALSE(fs::exists(folder.path() + "/stories/5/old"));
    EXPECT_FALSE(fs::exists(folder.path() + "/stories/6"));
    EXPECT_FALSE(fs::exists(folder.path() + "/stories/8"));
    store.removeAll();
    EXPECT_TRUE(store.records().empty());
    EXPECT_TRUE(fs::exists(folder.path() + "/model"));
}

TEST(NarrationStoreTest, KeepsSentenceTimesAndIgnoresDamagedOnes) {
    TempFolder folder;
    FileNarrationStore store{folder.path()};
    const std::vector<SentenceTime> times{{0, 0, 1000, 2500}, {0, 1, 2500, 4000}};
    ASSERT_TRUE(store.saveTimes(3, "j1", 2, times));
    EXPECT_EQ(store.loadTimes(3, "j1", 2), times);
    EXPECT_TRUE(store.loadTimes(3, "j1", 1).empty());
    const std::string path = folder.path() + "/stories/3/j1/chapter_2.times.json";
    for (const char* damaged : {"not json", "{}", "[[0,0,5]]", "[[0,0,\"a\",2]]",
                                "[[0,0,5,2]]", "[[0,0,0,9],[0,1,4,12]]", "[[-1,0,0,1]]"}) {
        std::ofstream(path) << damaged;
        EXPECT_TRUE(store.loadTimes(3, "j1", 2).empty()) << damaged;
    }
}

TEST(NarrationStoreTest, AJobNameCannotLeaveItsFolder) {
    TempFolder folder;
    FileNarrationStore store(folder.path());
    Record r = record(5);
    r.job = "../..";
    store.save(r);
    EXPECT_FALSE(store.load(5));
}

}  // namespace
}  // namespace littletales::narration
