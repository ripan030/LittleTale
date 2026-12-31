#include <gtest/gtest.h>
#include "app/app_context.h"
#include "mock_app.h"
#include "temp_dir.h"

#include <cstdlib>
#include <stdexcept>
#include <vector>

using namespace littletales;

TEST(AppContextTest, BuildsAWorkingApp) {
    std::vector<std::string> log;
    AppContext app(mockOptions(), [&log](const std::string& line) { log.push_back(line); });

    EXPECT_GT(app.child().id, 0);
    const auto themes = app.config().getAllThemes();
    ASSERT_FALSE(themes.empty());
    EXPECT_TRUE(app.manager().startStory(app.child().id, themes.front().id).ok());
    EXPECT_EQ(log, (std::vector<std::string>{"[Mode] Mock Provider", "[Model] dummy-mock-v1",
                                             "[Scoring] dummy-judge-v1"}));
}

TEST(AppContextTest, RejectsAStartItCannotComplete) {
    AppOptions no_key = mockOptions();
    no_key.use_dummy = false;
    EXPECT_THROW(AppContext{no_key}, std::runtime_error);

    AppOptions no_files = mockOptions();
    no_files.root_dir = "/nonexistent";
    EXPECT_THROW(AppContext{no_files}, std::runtime_error);
}

TEST(AppContextTest, ReadsTheMockDelayFromTheEnvironment) {
    const char* name = "LITTLETALES_DUMMY_DELAY_MS";
    setenv(name, "250", 1);
    EXPECT_EQ(optionsFromEnvironment(true).dummy_delay.count(), 250);
    setenv(name, "soon", 1);
    EXPECT_THROW(optionsFromEnvironment(true), std::runtime_error);
    unsetenv(name);
    EXPECT_EQ(optionsFromEnvironment(true).dummy_delay.count(), 0);
}

TEST(AppContextTest, StoriesAreStillThereAtTheNextStart) {
    const TempDir dir;
    AppOptions options = mockOptions();
    options.db_path = dir.file("library.db");

    int64_t child = 0;
    int64_t story = 0;
    {
        AppContext app(options);
        child = app.child().id;
        const auto theme = app.config().getAllThemes().front().id;
        const auto started = app.manager().startStory(child, theme);
        ASSERT_TRUE(started.ok()) << started.message;
        story = started.story_id;
    }

    AppContext app(options);
    EXPECT_EQ(app.child().id, child);
    const auto unfinished = app.repository().getRecoverableStories(child).value;
    ASSERT_EQ(unfinished.size(), 1u);
    EXPECT_EQ(unfinished[0].id, story);
    ASSERT_TRUE(app.manager().chooseBranch(story, "A").ok());
    EXPECT_EQ(app.repository().getCompletedStoriesByChild(child).value.size(), 1u);
}

TEST(AppContextTest, ASavedProfileIsNotOverwrittenAtTheNextStart) {
    const TempDir dir;
    AppOptions options = mockOptions();
    options.db_path = dir.file("library.db");
    {
        AppContext app(options);
        ChildProfile edited = app.child();
        edited.name = "Edited";
        ASSERT_TRUE(app.repository().saveChildProfile(edited).ok);
    }
    AppContext app(options);
    EXPECT_EQ(app.child().name, "Edited");
}

TEST(AppContextTest, CanStartWithoutAProfile) {
    AppOptions options = mockOptions();
    options.seed_profile = false;
    AppContext app(options);
    EXPECT_EQ(app.child().id, 0);
    EXPECT_TRUE(app.repository().listChildProfiles().value.empty());
}

TEST(AppContextTest, TheMockKeepsStoriesOnlyIfToldWhere) {
    const char* name = "LITTLETALES_DB";
    unsetenv(name);
    EXPECT_EQ(optionsFromEnvironment(true).db_path, "");

    setenv("XDG_DATA_HOME", "/data", 1);
    EXPECT_EQ(optionsFromEnvironment(false).db_path, "/data/littletales/littletales.db");
    unsetenv("XDG_DATA_HOME");

    setenv(name, "/elsewhere/library.db", 1);
    EXPECT_EQ(optionsFromEnvironment(true).db_path, "/elsewhere/library.db");
    EXPECT_EQ(optionsFromEnvironment(false).db_path, "/elsewhere/library.db");
    unsetenv(name);
}
