#include "fakes.h"

#include <memory>

namespace littletales::narration {
namespace {

namespace fs = std::filesystem;
using Names = std::vector<std::string>;

class NarrationServiceTest : public ::testing::Test {
protected:
    void SetUp() override { start(); }
    void start(Config config = testConfig()) {
        service = std::make_unique<NarrationService>(std::move(config), store, engine, model,
                                                     loop.poster());
    }
    void restart(const std::vector<StoryId>& live, Config config = testConfig()) {
        service.reset();
        engine.hold(false);
        loop.drain();
        start(std::move(config));
        service->reconcile(live);
    }
    AudioState state(StoryId id) { return service->status(id).state; }
    bool becomes(StoryId id, AudioState wanted) {
        return loop.until([&] { return state(id) == wanted; });
    }

    TempFolder folder;
    FileNarrationStore store{folder.path()};
    FakeEngine engine;
    FakeModel model;
    Loop loop;
    std::unique_ptr<NarrationService> service;
};

TEST_F(NarrationServiceTest, MakesEveryChapterAndIsThenReady) {
    ASSERT_EQ(service->request(story(1), "bedtime"), RequestResult::Queued);
    ASSERT_TRUE(becomes(1, AudioState::Ready));
    EXPECT_EQ(service->audio(1).size(), 2u);
    EXPECT_EQ(service->text(1).size(), 2u);
    EXPECT_EQ(service->status(1).tone, "bedtime");
    EXPECT_EQ(engine.voices().front().speakerId, 6);
    EXPECT_TRUE(loop.until([&] { return !engine.loaded(); }));  // Released when idle
}

TEST_F(NarrationServiceTest, RemembersTheToneAskedForLast) {
    EXPECT_EQ(service->lastTone(), "cheerful");  // The config's default
    service->request(story(1), "bedtime");
    EXPECT_EQ(service->lastTone(), "bedtime");
    service->request(story(1), "warm");  // Already there, so not a new choice
    EXPECT_EQ(service->lastTone(), "bedtime");
    service->removeStory(1);
    restart({});
    EXPECT_EQ(service->lastTone(), "bedtime");
    service->removeAll();
    EXPECT_EQ(service->lastTone(), "cheerful");
    store.saveLastTone("gone");  // No longer in the config
    EXPECT_EQ(service->lastTone(), "cheerful");
}

TEST_F(NarrationServiceTest, KeepsTheSentenceTimesOfAReadyStory) {
    StoryText told = story(1);
    told.chapters[1].paragraphs = {"One. Two."};
    service->request(told, "cheerful");
    ASSERT_TRUE(becomes(1, AudioState::Ready));
    EXPECT_EQ(service->times(1, 2),
              (std::vector<SentenceTime>{{0, 0, 1000, 2000}, {0, 1, 2000, 3000}}));
    // Audio made before there were times is still ready
    fs::remove(folder.path() + "/stories/1/" + store.load(1)->job + "/chapter_2.times.json");
    EXPECT_TRUE(service->times(1, 2).empty());
    EXPECT_EQ(state(1), AudioState::Ready);
    EXPECT_TRUE(service->times(9, 1).empty());
}

TEST_F(NarrationServiceTest, OnlyAFinishedStoryAndAKnownToneAreAccepted) {
    StoryText unfinished = story(1);
    unfinished.finished = false;
    EXPECT_EQ(service->request(unfinished, "cheerful"), RequestResult::NotAccepted);
    EXPECT_EQ(service->request(story(1), "shouty"), RequestResult::NotAccepted);
    EXPECT_EQ(state(1), AudioState::None);
}

TEST_F(NarrationServiceTest, IsNotPlayableUntilTheLastChapter) {
    engine.hold(true);
    service->request(story(1), "cheerful");
    ASSERT_TRUE(engine.began(1));
    ASSERT_TRUE(becomes(1, AudioState::Making));
    EXPECT_TRUE(service->audio(1).empty());
    EXPECT_EQ(service->status(1).chapters, 2);
    engine.hold(false);
    ASSERT_TRUE(becomes(1, AudioState::Ready));
}

TEST_F(NarrationServiceTest, RunsOneAtATimeOldestFirstAndIgnoresARepeat) {
    engine.hold(true);
    service->request(story(1), "cheerful");
    service->request(story(2), "cheerful");
    EXPECT_EQ(service->request(story(2), "bedtime"), RequestResult::AlreadyThere);
    ASSERT_TRUE(engine.began(1));
    EXPECT_EQ(state(2), AudioState::Waiting);
    engine.hold(false);
    ASSERT_TRUE(becomes(2, AudioState::Ready));
    EXPECT_EQ(engine.made(), (Names{"1-a", "1-b", "2-a", "2-b"}));
    EXPECT_EQ(service->request(story(1), "bedtime"), RequestResult::AlreadyThere);
}

TEST_F(NarrationServiceTest, AFailureLeavesNoAudioUntilAskedAgain) {
    engine.failOn = "1-b";
    service->request(story(1), "bedtime");
    ASSERT_TRUE(becomes(1, AudioState::Failed));
    EXPECT_TRUE(service->audio(1).empty());
    EXPECT_FALSE(service->status(1).error.empty());
    EXPECT_FALSE(fs::exists(folder.path() + "/stories/1/" + store.load(1)->job));

    restart({1});
    EXPECT_EQ(state(1), AudioState::Failed);
    EXPECT_EQ(engine.made().size(), 2u);  // Not retried by itself

    engine.failOn.clear();
    ASSERT_TRUE(service->retry(1));
    ASSERT_TRUE(becomes(1, AudioState::Ready));
    EXPECT_EQ(service->status(1).tone, "bedtime");
}

TEST_F(NarrationServiceTest, AnEngineThatWillNotStartFailsTheStory) {
    engine.failLoad = true;
    service->request(story(1), "cheerful");
    ASSERT_TRUE(becomes(1, AudioState::Failed));
    EXPECT_EQ(service->status(1).error, "No engine.");
}

TEST_F(NarrationServiceTest, UnfinishedWorkRestartsFromChapterOneWithItsOwnSettings) {
    engine.hold(true);
    service->request(story(1), "bedtime");
    service->request(story(2), "cheerful");
    ASSERT_TRUE(engine.began(1));
    ASSERT_TRUE(becomes(1, AudioState::Making));

    Config changed = testConfig();
    changed.speed = 1.5f;
    restart({1, 2}, changed);
    ASSERT_TRUE(becomes(2, AudioState::Ready));
    EXPECT_EQ(engine.made(), (Names{"1-a", "1-a", "1-b", "2-a", "2-b"}));
    EXPECT_FLOAT_EQ(engine.voices().back().speed, 0.9f);
}

TEST_F(NarrationServiceTest, DeletingTheRunningStoryStopsItAndGoesOn) {
    engine.hold(true);
    service->request(story(1), "cheerful");
    service->request(story(2), "cheerful");
    ASSERT_TRUE(engine.began(1));
    service->removeStory(1);
    ASSERT_TRUE(engine.began(2));
    engine.hold(false);
    ASSERT_TRUE(becomes(2, AudioState::Ready));
    EXPECT_EQ(state(1), AudioState::None);
    EXPECT_FALSE(fs::exists(folder.path() + "/stories/1"));
    EXPECT_EQ(engine.made(), (Names{"1-a", "2-a", "2-b"}));
}

TEST_F(NarrationServiceTest, DeletingAChildOrEverythingRemovesTheirAudio) {
    service->request(story(1, 10), "cheerful");
    service->request(story(2, 20), "cheerful");
    ASSERT_TRUE(becomes(2, AudioState::Ready));
    service->removeChild(10);
    EXPECT_EQ(state(1), AudioState::None);
    EXPECT_EQ(state(2), AudioState::Ready);
    service->removeAll();
    EXPECT_EQ(state(2), AudioState::None);
    EXPECT_FALSE(fs::exists(folder.path() + "/stories"));
}

TEST_F(NarrationServiceTest, StartingDropsStoriesThatNoLongerExist) {
    service->request(story(1), "cheerful");
    ASSERT_TRUE(becomes(1, AudioState::Ready));
    restart({2});
    EXPECT_FALSE(fs::exists(folder.path() + "/stories/1"));
}

TEST_F(NarrationServiceTest, MissingFilesMeanNoAudioAndItCanBeAskedForAgain) {
    service->request(story(1), "cheerful");
    ASSERT_TRUE(becomes(1, AudioState::Ready));
    fs::remove(service->audio(1).front());
    EXPECT_EQ(state(1), AudioState::None);
    EXPECT_EQ(service->request(story(1), "bedtime"), RequestResult::Queued);
    ASSERT_TRUE(becomes(1, AudioState::Ready));
}

TEST_F(NarrationServiceTest, WithoutTheModelNothingIsQueued) {
    model.present = false;
    EXPECT_EQ(service->request(story(1), "cheerful"), RequestResult::NeedsModel);
    EXPECT_EQ(state(1), AudioState::None);
    EXPECT_FALSE(fs::exists(folder.path() + "/stories/1"));
}

TEST_F(NarrationServiceTest, RequestsWaitForTheDownloadAndThenRun) {
    model.present = false;
    model.hold = true;
    EXPECT_EQ(service->modelState(), ModelState::Absent);
    service->downloadModel();
    service->downloadModel();  // Only one at a time
    EXPECT_EQ(service->modelState(), ModelState::Downloading);
    ASSERT_TRUE(loop.until([&] { return service->downloadPercent() == 40; }));
    EXPECT_EQ(service->request(story(1), "cheerful"), RequestResult::Queued);
    EXPECT_EQ(state(1), AudioState::Waiting);
    EXPECT_TRUE(engine.made().empty());
    model.hold = false;
    ASSERT_TRUE(becomes(1, AudioState::Ready));
    EXPECT_EQ(service->modelState(), ModelState::Installed);
    EXPECT_EQ(model.downloads, 1);
}

TEST_F(NarrationServiceTest, AFailedDownloadCanBeTriedAgain) {
    model.present = false;
    model.hold = true;
    model.works = false;
    service->downloadModel();
    service->request(story(1), "cheerful");
    model.hold = false;
    ASSERT_TRUE(loop.until([&] { return service->modelState() == ModelState::Failed; }));
    EXPECT_EQ(state(1), AudioState::Waiting);
    model.works = true;
    service->downloadModel();
    ASSERT_TRUE(becomes(1, AudioState::Ready));
}

TEST_F(NarrationServiceTest, ClosingStopsADownload) {
    model.present = false;
    model.hold = true;
    service->downloadModel();
    service.reset();
    loop.drain();
}

TEST_F(NarrationServiceTest, ClosingDoesNotWaitForTheStoryInHand) {
    engine.hold(true);  // Never released: only the stop can end it
    service->request(story(1), "cheerful");
    ASSERT_TRUE(engine.began(1));
    service.reset();
    loop.drain();  // News still on its way is dropped
    EXPECT_EQ(engine.made().size(), 1u);
}

}  // namespace
}  // namespace littletales::narration
