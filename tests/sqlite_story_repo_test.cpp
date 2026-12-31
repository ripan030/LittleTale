#include <gtest/gtest.h>
#include "repository/sqlite_story_repo.h"
#include "temp_dir.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>

using namespace littletales;
namespace fs = std::filesystem;

// What the contract in repository_test.cpp cannot show: what the file keeps.
namespace {

int64_t saveChild(IStoryRepository& repo) {
    ChildProfile profile;
    profile.name = "Aarav";
    profile.age = 6;
    profile.favourites = {"food: mango"};
    return repo.saveChildProfile(profile).value;
}

Stage1Payload introduction() {
    Stage1Payload payload;
    payload.title = "Aarav's \"big\" day; -- \xF0\x9F\x8C\x9F";
    payload.characters = {{"Milo", "A rabbit"}};
    payload.chapters = {{1, "one", {"First.", "Second."}}, {2, "two", {"Third."}}};
    payload.interaction.prompt = "Which way?";
    payload.interaction.choices = {
        {"A", "a", {{"event a1", "event a2"}, "end a"}},
        {"B", "b", {{"event b"}, "end b"}}};
    payload.summary = "So far";
    payload.story_state = {{"location", "Forest"}};
    return payload;
}

Stage2Payload continuation() {
    Stage2Payload payload;
    payload.chapters = {{3, "three", {"Fourth."}}, {4, "four", {"The last."}}};
    payload.ending = "Home again";
    payload.summary = "All of it";
    payload.story_state = {{"location", "Home"}};
    return payload;
}

std::string contents(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

}  // namespace

TEST(SqliteStoryRepositoryTest, KeepsEverythingAfterClosing) {
    const TempDir dir;
    const std::string path = dir.file("library.db");
    int64_t child = 0;
    int64_t story_id = 0;
    {
        SqliteStoryRepository repo(path);
        child = saveChild(repo);
        story_id = repo.createDraftStory(child, "forest", "model-1", "v2").value;
        ASSERT_TRUE(repo.commitStage1(story_id, introduction(), "model-1").ok);
        ASSERT_TRUE(repo.commitChoiceSelection(story_id, "B").ok);
    }
    {
        SqliteStoryRepository repo(path);
        ASSERT_EQ(repo.getRecoverableStories(child).value.size(), 1u);
        ASSERT_TRUE(repo.commitStage2(story_id, continuation(), "model-2").ok);
    }

    const SqliteStoryRepository repo(path);
    const ChildProfile profile = repo.getDefaultChildProfile().value.value();
    EXPECT_EQ(profile.id, child);
    EXPECT_EQ(profile.favourites, std::vector<std::string>{"food: mango"});

    const Story story = repo.getStoryById(story_id).value.value();
    EXPECT_EQ(story.status, StoryStatus::COMPLETED);
    EXPECT_EQ(story.title, introduction().title);
    EXPECT_EQ(story.theme_id, "forest");
    EXPECT_EQ(story.prompt_version, "v2");
    EXPECT_EQ(story.generation_model, "model-1");
    EXPECT_EQ(story.continuation_model, "model-2");
    ASSERT_EQ(story.characters.size(), 1u);
    EXPECT_EQ(story.characters[0].description, "A rabbit");
    ASSERT_EQ(story.chapters.size(), 4u);
    EXPECT_EQ(story.chapters[0].paragraphs, (std::vector<std::string>{"First.", "Second."}));
    EXPECT_EQ(story.interaction.value().prompt, "Which way?");
    EXPECT_EQ(story.interaction->choices[0].branch_outline.events.size(), 2u);
    ASSERT_NE(story.selectedChoice(), nullptr);
    EXPECT_EQ(story.selectedChoice()->branch_outline.ending_direction, "end b");
    EXPECT_EQ(story.ending, "Home again");
    EXPECT_EQ(story.summary, "All of it");
    EXPECT_EQ(story.story_state.at("location"), "Home");
    EXPECT_EQ(repo.getCompletedStoriesByChild(child).value.size(), 1u);
}

TEST(SqliteStoryRepositoryTest, AFailedWriteLeavesNothingBehind) {
    const TempDir dir;
    const std::string path = dir.file("library.db");
    SqliteStoryRepository repo(path);
    const int64_t id = repo.createDraftStory(saveChild(repo), "forest", "model", "v2").value;

    // Makes the step after the chapters fail
    Database(path).execute(
        "CREATE TRIGGER fail BEFORE INSERT ON interactions BEGIN "
        "SELECT RAISE(ABORT, 'no room'); END");

    EXPECT_FALSE(repo.commitStage1(id, introduction(), "model").ok);
    const Story story = repo.getStoryById(id).value.value();
    EXPECT_EQ(story.status, StoryStatus::DRAFT);
    EXPECT_TRUE(story.chapters.empty());
    EXPECT_TRUE(story.title.empty());
}

TEST(SqliteStoryRepositoryTest, CreatesAPrivateFileAndDirectory) {
    const TempDir dir;
    const std::string path = dir.file("new/deeper/library.db");
    const SqliteStoryRepository repo(path);

    EXPECT_EQ(fs::status(path).permissions(), fs::perms::owner_read | fs::perms::owner_write);
    EXPECT_EQ(fs::status(dir.file("new")).permissions(), fs::perms::owner_all);
    EXPECT_EQ(fs::status(dir.file("new/deeper")).permissions(), fs::perms::owner_all);
}

TEST(SqliteStoryRepositoryTest, LeavesAFileItCannotUseAsItWas) {
    const TempDir dir;

    const std::string garbage = dir.file("garbage.db");
    std::ofstream(garbage) << "This is not a database, but somebody may want it.";
    const std::string before = contents(garbage);
    EXPECT_THROW(SqliteStoryRepository{garbage}, std::runtime_error);
    EXPECT_EQ(contents(garbage), before);

    const std::string newer = dir.file("newer.db");
    Database(newer).execute("PRAGMA user_version = 99");
    const std::string saved = contents(newer);
    EXPECT_THROW(SqliteStoryRepository{newer}, std::runtime_error);
    EXPECT_EQ(contents(newer), saved);
}

TEST(SqliteStoryRepositoryTest, BringsAVersion1FileUpToDate) {
    TempDir dir;
    const std::string path = dir.file("library.db");
    int64_t id = 0, child = 0;
    {
        SqliteStoryRepository repo(path);
        ChildProfile profile;
        profile.name = "Aarav";
        profile.age = 6;
        profile.language = "English";
        child = repo.saveChildProfile(profile).value;
        id = repo.createDraftStory(child, "forest", "model", "v1").value;
    }
    {
        // As version 1 left it
        Database old(path);
        old.execute("DROP TABLE story_features");
        old.execute("ALTER TABLE stories DROP COLUMN favourite");
        old.execute("ALTER TABLE stories DROP COLUMN last_page");
        old.execute("ALTER TABLE stories DROP COLUMN last_read_at");
        old.execute("ALTER TABLE child_profile DROP COLUMN pronoun");
        old.execute("DROP TABLE themes");
        old.execute("DROP TABLE usage_log");
        old.execute("PRAGMA user_version = 1");
    }

    SqliteStoryRepository repo(path);
    const auto stories = repo.getRecoverableStories(child);
    ASSERT_TRUE(stories.ok) << stories.message;
    ASSERT_EQ(stories.value.size(), 1u);
    EXPECT_EQ(stories.value[0].id, id);
    EXPECT_FALSE(stories.value[0].favourite);
    EXPECT_EQ(stories.value[0].last_page, 0);
}

TEST(SqliteStoryRepositoryTest, BringsAVersion2FileUpToDate) {
    TempDir dir;
    const std::string path = dir.file("library.db");
    int64_t id = 0, child = 0;
    {
        SqliteStoryRepository repo(path);
        child = saveChild(repo);
        id = repo.createDraftStory(child, "forest", "model", "v1").value;
        ASSERT_TRUE(repo.setFavourite(id, true).ok);
    }
    {
        // As version 2 left it
        Database old(path);
        old.execute("DROP TABLE story_features");
        old.execute("ALTER TABLE stories DROP COLUMN last_page");
        old.execute("ALTER TABLE stories DROP COLUMN last_read_at");
        old.execute("ALTER TABLE child_profile DROP COLUMN pronoun");
        old.execute("DROP TABLE themes");
        old.execute("DROP TABLE usage_log");
        old.execute("PRAGMA user_version = 2");
    }

    SqliteStoryRepository repo(path);
    const auto stories = repo.getRecoverableStories(child);
    ASSERT_TRUE(stories.ok) << stories.message;
    ASSERT_EQ(stories.value.size(), 1u);
    EXPECT_TRUE(stories.value[0].favourite);
    EXPECT_EQ(stories.value[0].last_page, 0);
}

TEST(SqliteStoryRepositoryTest, BringsAVersion3FileUpToDate) {
    TempDir dir;
    const std::string path = dir.file("library.db");
    int64_t child = 0;
    {
        SqliteStoryRepository repo(path);
        child = saveChild(repo);
    }
    {
        // As version 3 left it
        Database old(path);
        old.execute("DROP TABLE story_features");
        old.execute("ALTER TABLE child_profile DROP COLUMN pronoun");
        old.execute("DROP TABLE themes");
        old.execute("DROP TABLE usage_log");
        old.execute("PRAGMA user_version = 3");
    }

    SqliteStoryRepository repo(path);
    const auto profile = repo.getChildProfile(child);
    ASSERT_TRUE(profile.ok) << profile.message;
    ASSERT_TRUE(profile.value.has_value());
    EXPECT_EQ(profile.value->pronoun, "");
}

TEST(SqliteStoryRepositoryTest, BringsAVersion4FileUpToDate) {
    TempDir dir;
    const std::string path = dir.file("library.db");
    int64_t child = 0;
    {
        SqliteStoryRepository repo(path);
        child = saveChild(repo);
    }
    {
        // As version 4 left it
        Database old(path);
        old.execute("DROP TABLE story_features");
        old.execute("DROP TABLE themes");
        old.execute("DROP TABLE usage_log");
        old.execute("PRAGMA user_version = 4");
    }

    SqliteStoryRepository repo(path);
    EXPECT_TRUE(repo.getChildProfile(child).value.has_value());
    const auto saved = repo.saveTheme({0, "Village", "A well", "gentle", "leaf"});
    ASSERT_TRUE(saved.ok) << saved.message;
    EXPECT_EQ(repo.listThemes().value.size(), 1u);
}

TEST(SqliteStoryRepositoryTest, BringsAVersion5FileUpToDate) {
    TempDir dir;
    const std::string path = dir.file("stories.db");
    { SqliteStoryRepository repo(path); }
    {
        Database old(path);  // As version 5 left it
        old.execute("DROP TABLE story_features");
        old.execute("DROP TABLE usage_log; PRAGMA user_version = 5");
    }
    SqliteStoryRepository repo(path);
    EXPECT_TRUE(repo.recordUsage({1, 1, 1, UsageRole::Writer, {"a", 5, 0, 1, 0}}).ok);
    EXPECT_EQ(repo.getTotalUsage().value.size(), 1u);
}

TEST(SqliteStoryRepositoryTest, BringsAVersion6FileUpToDate) {
    TempDir dir;
    const std::string path = dir.file("library.db");
    int64_t child = 0, id = 0;
    {
        SqliteStoryRepository repo(path);
        child = saveChild(repo);
        id = repo.createDraftStory(child, "forest", "model", "v8").value;
        ASSERT_TRUE(repo.setFavourite(id, true).ok);
    }
    Database(path).execute("DROP TABLE story_features; PRAGMA user_version = 6");

    const SqliteStoryRepository repo(path);
    const auto features = repo.listFeatures(child).value;
    ASSERT_EQ(features.size(), 1u);
    EXPECT_EQ(features[0].story_id, id);
    EXPECT_EQ(features[0].theme, "forest");
    EXPECT_EQ(features[0].source, "parent");
    EXPECT_EQ(features[0].problem_kind, "");
    EXPECT_TRUE(features[0].favourite);
}

// Version 7 came from a branch that was not released, but libraries have it
TEST(SqliteStoryRepositoryTest, BringsAVersion7FileUpToDate) {
    TempDir dir;
    const std::string path = dir.file("library.db");
    int64_t child = 0, kept = 0, untracked = 0;
    {
        SqliteStoryRepository repo(path);
        child = saveChild(repo);
        kept = repo.createDraftStory(child, "forest", "model", "v9").value;
        untracked = repo.createDraftStory(child, "forest", "model", "v9").value;
    }
    {
        Database old(path);  // As version 7 left it
        old.execute(
            "DROP TABLE story_features;"
            "ALTER TABLE child_profile ADD COLUMN auto_stories INTEGER NOT NULL DEFAULT 0;"
            "CREATE TABLE story_features (story_id INTEGER PRIMARY KEY, child_id INTEGER NOT NULL,"
            " theme TEXT NOT NULL, source TEXT NOT NULL, age INTEGER NOT NULL,"
            " language TEXT NOT NULL, suggested_problem TEXT, suggested_friend TEXT,"
            " problem_kind TEXT, friend_kind TEXT, action_a TEXT, action_b TEXT,"
            " chosen_action TEXT, chosen_by TEXT, explored INTEGER NOT NULL DEFAULT 0,"
            " recommender_version INTEGER NOT NULL DEFAULT 0, created_at TEXT NOT NULL);"
            "CREATE TABLE story_events (id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " child_id INTEGER NOT NULL, story_id INTEGER NOT NULL, type TEXT NOT NULL,"
            " value TEXT NOT NULL DEFAULT '', page INTEGER NOT NULL DEFAULT 0,"
            " created_at TEXT NOT NULL);"
            "CREATE INDEX events_by_story ON story_events(story_id, type);"
            "CREATE INDEX features_by_child ON story_features(child_id);"
            "PRAGMA user_version = 7");
        const std::string ids = std::to_string(child);
        const std::string one = std::to_string(kept);
        // The story kept, and story 90, which was deleted after being starred
        old.execute(("INSERT INTO story_features (story_id, child_id, theme, source, age,"
                     " language, suggested_problem, suggested_friend, problem_kind,"
                     " friend_kind, explored, created_at) VALUES "
                     "(" + one + ", " + ids + ", 'forest', 'auto', 6, 'English', 'shy', 'frog',"
                     " 'finding', 'bird', 1, '2026-12-01T10:00:00Z'),"
                     "(90, " + ids + ", 'forest', 'parent', 6, 'English', NULL, NULL, NULL,"
                     " NULL, 0, '2026-12-02T10:00:00Z')").c_str());
        old.execute(("INSERT INTO story_events (child_id, story_id, type, value, created_at) "
                     "VALUES (" + ids + ", " + one + ", 'rated', 'no', 'x'),"
                     "(" + ids + ", " + one + ", 'rated', 'loved', 'x'),"
                     "(" + ids + ", " + one + ", 'finished', '', 'x'),"
                     "(" + ids + ", " + one + ", 'finished', '', 'x'),"
                     "(" + ids + ", 90, 'favourite', '0', 'x'),"
                     "(" + ids + ", 90, 'favourite', '1', 'x')").c_str());
    }
    {
        SqliteStoryRepository repo(path);
        const auto features = repo.listFeatures(child).value;
        ASSERT_EQ(features.size(), 3u);
        EXPECT_EQ(features[0].story_id, kept);
        EXPECT_EQ(features[0].problem_kind, "finding");
        EXPECT_EQ(features[0].friend_kind, "bird");
        EXPECT_EQ(features[0].suggested_problem, "shy");
        EXPECT_EQ(features[0].suggested_friend, "frog");
        EXPECT_EQ(features[0].rating, "loved");
        EXPECT_EQ(features[0].finishes, 2);
        EXPECT_EQ(features[0].source, "suggestion");
        EXPECT_TRUE(features[0].explored);
        EXPECT_EQ(features[1].story_id, untracked);
        EXPECT_EQ(features[2].story_id, 90);
        EXPECT_EQ(features[2].problem_kind, "");
        EXPECT_TRUE(features[2].favourite);
        // The column left behind does not get in the way of a new profile
        EXPECT_GT(saveChild(repo), child);
    }
    // Opens again as it now is, with nothing of the old tables
    EXPECT_NO_THROW(SqliteStoryRepository{path});
    Database after(path);
    Statement left = after.prepare(
        "SELECT COUNT(*) FROM sqlite_master WHERE name IN ('story_events', 'story_features_v7')");
    ASSERT_TRUE(left.step());
    EXPECT_EQ(left.integer(0), 0);
}

TEST(SqliteStoryRepositoryTest, KeepsThemesAfterClosing) {
    TempDir dir;
    const std::string path = dir.file("library.db");
    { SqliteStoryRepository(path).saveTheme({0, "Village", "A well", "funny", "boat"}); }

    const SqliteStoryRepository repo(path);
    const auto themes = repo.listThemes().value;
    ASSERT_EQ(themes.size(), 1u);
    EXPECT_EQ(themes[0].setting, "A well");
    EXPECT_EQ(themes[0].mood, "funny");
    EXPECT_EQ(themes[0].picture, "boat");
}

namespace {

// Whether `text` is anywhere in the library's files
bool isOnDisk(const std::string& path, const std::string& text) {
    for (const char* suffix : {"", "-wal", "-journal"}) {
        if (contents(path + suffix).find(text) != std::string::npos) return true;
    }
    return false;
}

}  // namespace

// Checked while the library is open: closing it would tidy up anyway
TEST(SqliteStoryRepositoryTest, NothingDeletedIsLeftInTheFiles) {
    const TempDir dir;
    const std::string path = dir.file("library.db");
    SqliteStoryRepository repo(path);

    const int64_t child = saveChild(repo);
    const auto story = [&](const std::string& words) {
        Stage1Payload payload = introduction();
        payload.chapters[0].paragraphs = {words};
        const int64_t id = repo.createDraftStory(child, "forest", "model", "v8").value;
        EXPECT_TRUE(repo.commitStage1(id, payload, "model").ok);
        EXPECT_TRUE(isOnDisk(path, words));
        return id;
    };

    const int64_t first = story("The purple elephant sneezed.");
    ASSERT_TRUE(repo.setLastPage(first, 1).ok);
    ASSERT_TRUE(repo.deleteStory(first).ok);
    EXPECT_FALSE(isOnDisk(path, "purple elephant"));

    const int64_t theme = repo.saveTheme({0, "Village", "A turquoise well", "gentle", "leaf"}).value;
    ASSERT_TRUE(isOnDisk(path, "turquoise well"));
    ASSERT_TRUE(repo.deleteTheme(theme).ok);
    EXPECT_FALSE(isOnDisk(path, "turquoise well"));

    story("The orange tiger yawned.");
    ASSERT_TRUE(repo.deleteChildProfile(child).ok);
    EXPECT_FALSE(isOnDisk(path, "orange tiger"));
    EXPECT_FALSE(isOnDisk(path, "Aarav"));

    saveChild(repo);
    ASSERT_TRUE(isOnDisk(path, "Aarav"));
    ASSERT_TRUE(repo.deleteAllData().ok);
    EXPECT_FALSE(isOnDisk(path, "Aarav"));
}

TEST(SqliteStoryRepositoryTest, DeletingWorksWhileAnotherWindowIsOpen) {
    const TempDir dir;
    const std::string path = dir.file("library.db");
    SqliteStoryRepository repo(path);
    const SqliteStoryRepository other(path);
    const int64_t child = saveChild(repo);
    ASSERT_EQ(other.listChildProfiles().value.size(), 1u);

    ASSERT_TRUE(repo.deleteChildProfile(child).ok);
    EXPECT_FALSE(isOnDisk(path, "Aarav"));
    EXPECT_TRUE(other.listChildProfiles().value.empty());
}

TEST(SqliteStoryRepositoryTest, TheFilesBesideTheLibraryArePrivateAndGoWhenItCloses) {
    const TempDir dir;
    const std::string path = dir.file("library.db");
    {
        SqliteStoryRepository repo(path);
        saveChild(repo);
        for (const char* suffix : {"-wal", "-shm"}) {
            ASSERT_TRUE(fs::exists(path + suffix)) << suffix;
            EXPECT_EQ(fs::status(path + suffix).permissions(),
                      fs::perms::owner_read | fs::perms::owner_write) << suffix;
        }
    }
    EXPECT_FALSE(fs::exists(path + "-wal"));
    EXPECT_FALSE(fs::exists(path + "-shm"));
}

TEST(DatabaseTest, OnlyAQuickWriteDoesNotWaitForTheDisk) {
    const TempDir dir;
    Database db(dir.file("library.db"));
    const auto synchronous = [&db] {
        Statement query = db.prepare("PRAGMA synchronous");
        query.step();
        return query.integer(0);
    };
    constexpr int kNormal = 1, kFull = 2;
    using Kind = Transaction::Kind;

    // Without the log it always waits
    { Transaction quick(db, Kind::QuickWrite); EXPECT_EQ(synchronous(), kFull); }

    db.useWriteAheadLog();
    ASSERT_TRUE(db.usesWriteAheadLog());
    { Transaction quick(db, Kind::QuickWrite); EXPECT_EQ(synchronous(), kNormal); }
    { Transaction write(db, Kind::Write); EXPECT_EQ(synchronous(), kFull); }
}
