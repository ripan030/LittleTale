#include "repository/sqlite_story_repo.h"

#include <algorithm>
#include <utility>

#include <nlohmann/json.hpp>

#include "repository/repository_rules.h"

namespace littletales {

namespace {

using nlohmann::json;
using repository_rules::currentUtcTimestamp;

// Kept in the file's user_version. When the schema changes, raise it and teach
// migrate() to bring older files up to date: they hold real stories.
constexpr int kSchemaVersion = 8;

constexpr const char* kSchema = R"sql(
CREATE TABLE child_profile (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    name            TEXT NOT NULL,
    age             INTEGER NOT NULL CHECK (age > 0),
    language        TEXT NOT NULL,
    favourites_json TEXT NOT NULL,
    created_at      TEXT NOT NULL
);
CREATE TABLE stories (
    id                 INTEGER PRIMARY KEY AUTOINCREMENT,
    child_id           INTEGER NOT NULL REFERENCES child_profile(id),
    theme              TEXT NOT NULL,
    title              TEXT NOT NULL DEFAULT '',
    status             TEXT NOT NULL CHECK (status IN ('DRAFT', 'WAITING_FOR_CHOICE',
                           'STAGE2_GENERATING', 'COMPLETED', 'FAILED', 'BLOCKED')),
    summary            TEXT NOT NULL DEFAULT '',
    story_state_json   TEXT NOT NULL DEFAULT '{}',
    characters_json    TEXT NOT NULL DEFAULT '[]',
    ending             TEXT,
    generation_model   TEXT NOT NULL,
    continuation_model TEXT NOT NULL DEFAULT '',
    prompt_version     TEXT NOT NULL,
    retry_count        INTEGER NOT NULL DEFAULT 0,
    last_error         TEXT NOT NULL DEFAULT '',
    created_at         TEXT NOT NULL,
    updated_at         TEXT NOT NULL
);
CREATE INDEX stories_by_child ON stories(child_id, status);
CREATE TABLE chapters (
    story_id        INTEGER NOT NULL REFERENCES stories(id) ON DELETE CASCADE,
    chapter_number  INTEGER NOT NULL CHECK (chapter_number BETWEEN 1 AND 4),
    title           TEXT NOT NULL,
    paragraphs_json TEXT NOT NULL,
    PRIMARY KEY (story_id, chapter_number)
);
CREATE TABLE interactions (
    story_id           INTEGER PRIMARY KEY REFERENCES stories(id) ON DELETE CASCADE,
    question           TEXT NOT NULL,
    choices_json       TEXT NOT NULL,
    selected_choice_id TEXT
);
)sql";

// Version 8. No foreign key: what was learnt outlives the story.
constexpr const char* kFeaturesSchema = R"sql(
CREATE TABLE story_features (
    story_id          INTEGER PRIMARY KEY,
    child_id          INTEGER NOT NULL,
    theme             TEXT NOT NULL,
    problem_kind      TEXT NOT NULL DEFAULT '',
    friend_kind       TEXT NOT NULL DEFAULT '',
    suggested_problem TEXT NOT NULL DEFAULT '',
    suggested_friend  TEXT NOT NULL DEFAULT '',
    rating            TEXT NOT NULL DEFAULT '' CHECK (rating IN ('', 'loved', 'ok', 'no')),
    finishes          INTEGER NOT NULL DEFAULT 0,
    favourite         INTEGER NOT NULL DEFAULT 0,
    source            TEXT NOT NULL DEFAULT 'parent' CHECK (source IN ('parent', 'suggestion')),
    explored          INTEGER NOT NULL DEFAULT 0,
    created_at        TEXT NOT NULL
);
CREATE INDEX features_by_child ON story_features(child_id);
)sql";

// Version 7 was never released: it kept the same facts in story_features of
// another shape and in a log of events. Its auto stories count as suggested.
constexpr const char* kCopyVersion7 = R"sql(
INSERT INTO story_features (story_id, child_id, theme, problem_kind, friend_kind,
    suggested_problem, suggested_friend, rating, finishes, favourite, source, explored,
    created_at)
SELECT o.story_id, o.child_id, o.theme,
    COALESCE(o.problem_kind, ''), COALESCE(o.friend_kind, ''),
    COALESCE(o.suggested_problem, ''), COALESCE(o.suggested_friend, ''),
    COALESCE((SELECT value FROM story_events e WHERE e.story_id = o.story_id
              AND e.type = 'rated' ORDER BY e.id DESC LIMIT 1), ''),
    (SELECT COUNT(*) FROM story_events e
     WHERE e.story_id = o.story_id AND e.type = 'finished'),
    COALESCE((SELECT favourite FROM stories s WHERE s.id = o.story_id),
             (SELECT value = '1' FROM story_events e WHERE e.story_id = o.story_id
              AND e.type = 'favourite' ORDER BY e.id DESC LIMIT 1), 0),
    CASE o.source WHEN 'parent' THEN 'parent' ELSE 'suggestion' END,
    o.explored, o.created_at
FROM story_features_v7 o;
)sql";

// Brings any older file to version 8
void addFeatures(Database& db, std::int64_t version) {
    if (version == 7) {
        // An index keeps its name when its table is renamed
        db.execute("DROP INDEX features_by_child;"
                   "ALTER TABLE story_features RENAME TO story_features_v7");
    }
    db.execute(kFeaturesSchema);
    if (version == 7) {
        db.execute(kCopyVersion7);
        db.execute("DROP TABLE story_features_v7; DROP TABLE story_events");
    }
    // Stories from before anything was kept of them
    db.execute("INSERT INTO story_features (story_id, child_id, theme, favourite, created_at) "
               "SELECT id, child_id, theme, favourite, created_at FROM stories "
               "WHERE id NOT IN (SELECT story_id FROM story_features)");
}

void migrate(Database& db) {
    // Locked first, so two programs starting together cannot both create
    Transaction transaction(db, Transaction::Kind::Write);
    Statement query = db.prepare("PRAGMA user_version");
    query.step();
    const auto version = query.integer(0);
    query.step();  // Finish reading before the schema changes

    if (version > kSchemaVersion) {
        throw std::runtime_error("It was written by a newer version of LittleTales.");
    }
    if (version < kSchemaVersion) {
        if (version == 0) {
            db.execute(kSchema);  // Version 1
        }
        if (version < 2) {
            db.execute("ALTER TABLE stories ADD COLUMN favourite INTEGER NOT NULL DEFAULT 0");
        }
        if (version < 3) {
            db.execute("ALTER TABLE stories ADD COLUMN last_page INTEGER NOT NULL DEFAULT 0");
            db.execute("ALTER TABLE stories ADD COLUMN last_read_at TEXT NOT NULL DEFAULT ''");
        }
        if (version < 4) {
            db.execute("ALTER TABLE child_profile ADD COLUMN pronoun TEXT NOT NULL DEFAULT ''");
        }
        if (version < 5) {
            db.execute("CREATE TABLE themes ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT, "
                       "name TEXT NOT NULL, setting TEXT NOT NULL, mood TEXT NOT NULL, "
                       "picture TEXT NOT NULL, deleted INTEGER NOT NULL DEFAULT 0)");
        }
        if (version < 6) {
            // No foreign key: what was spent outlives the story
            db.execute("CREATE TABLE usage_log ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT, "
                       "story_id INTEGER NOT NULL, stage INTEGER NOT NULL, "
                       "draft INTEGER NOT NULL, "
                       "role TEXT NOT NULL CHECK (role IN ('writer', 'judge')), "
                       "model TEXT NOT NULL, input_tokens INTEGER NOT NULL, "
                       "cached_tokens INTEGER NOT NULL, output_tokens INTEGER NOT NULL, "
                       "thought_tokens INTEGER NOT NULL, created_at TEXT NOT NULL);"
                       "CREATE INDEX usage_by_story ON usage_log(story_id)");
        }
        if (version < 8) {
            addFeatures(db, version);
        }
        db.execute(("PRAGMA user_version = " + std::to_string(kSchemaVersion)).c_str());
    }
    transaction.commit();
}

json choicesToJson(const std::vector<Choice>& choices) {
    json result = json::array();
    for (const auto& choice : choices) {
        result.push_back({{"id", choice.choice_id},
                          {"text", choice.label},
                          {"picture", choice.picture},
                          {"branch_outline", choice.branch_outline}});
    }
    return result;
}

std::vector<Choice> choicesFromJson(const std::string& text) {
    std::vector<Choice> choices;
    for (const auto& entry : json::parse(text)) {
        const json& outline = entry.at("branch_outline");
        choices.push_back({entry.at("id").get<std::string>(),
                           entry.at("text").get<std::string>(),
                           {outline.at("events").get<std::vector<std::string>>(),
                            outline.at("ending_direction").get<std::string>()},
                           entry.value("picture", "")});
    }
    return choices;
}

std::vector<Character> charactersFromJson(const std::string& text) {
    std::vector<Character> characters;
    for (const auto& entry : json::parse(text)) {
        characters.push_back({entry.at("name").get<std::string>(),
                              entry.at("description").get<std::string>()});
    }
    return characters;
}

template <typename T = int64_t>
Result<T, RepoError> failure(RepoError error, const std::string& message) {
    return Result<T, RepoError>::failure(error, message);
}

Result<int64_t, RepoError> success(int64_t id) {
    return Result<int64_t, RepoError>::success(id);
}

// Empty if there is no such story
std::optional<StoryStatus> statusOf(Database& db, int64_t story_id) {
    Statement query = db.prepare("SELECT status FROM stories WHERE id = ?");
    query.bind(story_id);
    if (!query.step()) {
        return std::nullopt;
    }
    const auto status = storyStatusFromString(query.text(0));
    if (!status) {
        throw std::runtime_error("Unknown story status: " + query.text(0));
    }
    return status;
}

void insertChapters(Database& db, int64_t story_id, const std::vector<Chapter>& chapters) {
    for (const auto& chapter : chapters) {
        db.prepare("INSERT INTO chapters (story_id, chapter_number, title, paragraphs_json) "
                   "VALUES (?, ?, ?, ?)")
            .bind(story_id)
            .bind(chapter.chapter_number)
            .bind(chapter.title)
            .bind(json(chapter.paragraphs).dump())
            .run();
    }
}

// Deleted themes that no story uses
void purgeThemes(Database& db) {
    db.prepare("DELETE FROM themes WHERE deleted = 1 AND NOT EXISTS "
               "(SELECT 1 FROM stories WHERE theme = ? || themes.id)")
        .bind(std::string(kCustomThemePrefix))
        .run();
}

std::optional<ChildProfile> readProfile(Statement& query) {
    if (!query.step()) {
        return std::nullopt;
    }
    ChildProfile profile;
    profile.id = query.integer(0);
    profile.name = query.text(1);
    profile.age = static_cast<int>(query.integer(2));
    profile.language = query.text(3);
    profile.favourites = json::parse(query.text(4)).get<std::vector<std::string>>();
    profile.pronoun = query.text(5);
    return profile;
}

std::vector<StorySummary> readSummaries(Statement& query) {
    std::vector<StorySummary> summaries;
    while (query.step()) {
        StorySummary summary;
        summary.id = query.integer(0);
        summary.child_id = query.integer(1);
        summary.title = query.text(2);
        summary.theme = query.text(3);
        summary.status = storyStatusFromString(query.text(4)).value();
        summary.created_at = query.text(5);
        summary.updated_at = query.text(6);
        summary.favourite = query.integer(7) != 0;
        summary.last_page = static_cast<int>(query.integer(8));
        summary.last_read_at = query.text(9);
        summary.summary = query.text(10);
        summary.rating = query.text(11);
        summaries.push_back(std::move(summary));
    }
    return summaries;
}

// Columns: stage, role, model and the four sums
std::vector<UsageSum> readUsage(Statement& query) {
    std::vector<UsageSum> sums;
    while (query.step()) {
        UsageSum sum;
        sum.stage = static_cast<int>(query.integer(0));
        sum.role = query.text(1) == "judge" ? UsageRole::Judge : UsageRole::Writer;
        sum.tokens = {query.text(2), query.integer(3), query.integer(4), query.integer(5),
                      query.integer(6)};
        sums.push_back(std::move(sum));
    }
    return sums;
}

#define USAGE_SUMS "SUM(input_tokens), SUM(cached_tokens), SUM(output_tokens), " \
    "SUM(thought_tokens) FROM usage_log"

#define FEATURE_COLUMNS "story_id, child_id, theme, problem_kind, friend_kind, " \
    "suggested_problem, suggested_friend, rating, finishes, favourite, source, explored, " \
    "created_at"

std::vector<StoryFeatures> readFeatures(Statement& query) {
    std::vector<StoryFeatures> found;
    while (query.step()) {
        found.push_back({query.integer(0), query.integer(1), query.text(2), query.text(3),
                         query.text(4), query.text(5), query.text(6), query.text(7),
                         static_cast<int>(query.integer(8)), query.integer(9) != 0,
                         query.text(10), query.integer(11) != 0, query.text(12)});
    }
    return found;
}

#define SUMMARY_COLUMNS "id, child_id, title, theme, status, created_at, updated_at, favourite, " \
    "last_page, last_read_at, summary, " \
    "(SELECT rating FROM story_features f WHERE f.story_id = stories.id)"

}  // namespace

SqliteStoryRepository::SqliteStoryRepository(const std::string& path) try : db_(path) {
    db_.execute("PRAGMA secure_delete = ON");  // Deleted details do not linger
    migrate(db_);
    db_.useWriteAheadLog();  // Last: a file that cannot be used is left as it was
} catch (const std::exception& e) {
    throw std::runtime_error("Cannot open the story library at " + path + ": " + e.what());
}

template <typename T, typename Work>
Result<T, RepoError> SqliteStoryRepository::inTransaction(Transaction::Kind kind,
                                                          Work work) const {
    std::lock_guard<std::mutex> lock(mutex_);
    try {
        Transaction transaction(db_, kind);
        Result<T, RepoError> result = work();
        if (result.ok) {
            transaction.commit();
        }
        return result;
    } catch (const DatabaseError& e) {
        return failure<T>(
            e.isConstraint() ? RepoError::ConstraintViolation : RepoError::InternalError,
            e.what());
    } catch (const std::exception& e) {
        return failure<T>(RepoError::InternalError, e.what());
    }
}

template <typename Work>
Result<int64_t, RepoError> SqliteStoryRepository::deleteInTransaction(Work work) {
    const auto result = inTransaction<int64_t>(Transaction::Kind::Write, work);
    if (result.ok) {
        std::lock_guard<std::mutex> lock(mutex_);
        db_.emptyWriteAheadLog();
    }
    return result;
}

// -----------------------------------------------------------------------------
// Child profile
// -----------------------------------------------------------------------------

Result<int64_t, RepoError> SqliteStoryRepository::saveChildProfile(const ChildProfile& profile) {
    if (!repository_rules::isStorable(profile)) {
        return failure(RepoError::ConstraintViolation, "Incomplete profile");
    }

    return inTransaction<int64_t>(Transaction::Kind::Write, [&] {
        const std::string favourites = json(profile.favourites).dump();
        if (profile.id == 0) {
            db_.prepare("INSERT INTO child_profile "
                        "(name, age, language, favourites_json, pronoun, created_at) "
                        "VALUES (?, ?, ?, ?, ?, ?)")
                .bind(profile.name)
                .bind(profile.age)
                .bind(profile.language)
                .bind(favourites)
                .bind(profile.pronoun)
                .bind(currentUtcTimestamp())
                .run();
            return success(db_.lastInsertId());
        }

        db_.prepare("UPDATE child_profile SET name = ?, age = ?, language = ?, "
                    "favourites_json = ?, pronoun = ? WHERE id = ?")
            .bind(profile.name)
            .bind(profile.age)
            .bind(profile.language)
            .bind(favourites)
            .bind(profile.pronoun)
            .bind(profile.id)
            .run();
        return db_.changes() ? success(profile.id)
                             : failure(RepoError::NotFound, "Profile not found");
    });
}

Result<std::optional<ChildProfile>, RepoError> SqliteStoryRepository::getChildProfile(
    int64_t child_id) const {
    using Found = std::optional<ChildProfile>;
    return inTransaction<Found>(Transaction::Kind::Read, [&] {
        Statement query = db_.prepare(
            "SELECT id, name, age, language, favourites_json, pronoun FROM child_profile WHERE id = ?");
        query.bind(child_id);
        return Result<Found, RepoError>::success(readProfile(query));
    });
}

Result<std::optional<ChildProfile>, RepoError>
SqliteStoryRepository::getDefaultChildProfile() const {
    using Found = std::optional<ChildProfile>;
    return inTransaction<Found>(Transaction::Kind::Read, [&] {
        // The MVP has one child; the first one saved
        Statement query = db_.prepare(
            "SELECT id, name, age, language, favourites_json, pronoun FROM child_profile "
            "ORDER BY id LIMIT 1");
        return Result<Found, RepoError>::success(readProfile(query));
    });
}

Result<std::vector<ChildProfile>, RepoError> SqliteStoryRepository::listChildProfiles() const {
    using Found = std::vector<ChildProfile>;
    return inTransaction<Found>(Transaction::Kind::Read, [&] {
        Statement query = db_.prepare(
            "SELECT id, name, age, language, favourites_json, pronoun FROM child_profile "
            "ORDER BY id");
        Found profiles;
        while (auto profile = readProfile(query)) {
            profiles.push_back(std::move(*profile));
        }
        return Result<Found, RepoError>::success(std::move(profiles));
    });
}

Result<int64_t, RepoError> SqliteStoryRepository::deleteChildProfile(int64_t child_id) {
    return deleteInTransaction([&] {
        // The stories first: they refer to the profile
        db_.prepare("DELETE FROM stories WHERE child_id = ?").bind(child_id).run();
        db_.prepare("DELETE FROM story_features WHERE child_id = ?").bind(child_id).run();
        db_.prepare("DELETE FROM child_profile WHERE id = ?").bind(child_id).run();
        if (!db_.changes()) return failure(RepoError::NotFound, "Profile not found");
        purgeThemes(db_);
        return success(child_id);
    });
}

Result<int64_t, RepoError> SqliteStoryRepository::deleteAllData() {
    return deleteInTransaction([&] {
        db_.execute("DELETE FROM stories; DELETE FROM child_profile; DELETE FROM themes;"
                    "DELETE FROM story_features");
        return success(0);
    });
}

// -----------------------------------------------------------------------------
// Themes
// -----------------------------------------------------------------------------

Result<int64_t, RepoError> SqliteStoryRepository::saveTheme(const CustomTheme& theme) {
    if (!repository_rules::isStorable(theme)) {
        return failure(RepoError::ConstraintViolation, "Incomplete theme");
    }
    return inTransaction<int64_t>(Transaction::Kind::Write, [&] {
        if (theme.id == 0) {
            db_.prepare("INSERT INTO themes (name, setting, mood, picture) VALUES (?, ?, ?, ?)")
                .bind(theme.name)
                .bind(theme.setting)
                .bind(theme.mood)
                .bind(theme.picture)
                .run();
            return success(db_.lastInsertId());
        }
        db_.prepare("UPDATE themes SET name = ?, setting = ?, mood = ?, picture = ? "
                    "WHERE id = ? AND deleted = 0")
            .bind(theme.name)
            .bind(theme.setting)
            .bind(theme.mood)
            .bind(theme.picture)
            .bind(theme.id)
            .run();
        return db_.changes() ? success(theme.id)
                             : failure(RepoError::NotFound, "Theme not found");
    });
}

Result<std::vector<CustomTheme>, RepoError> SqliteStoryRepository::listThemes() const {
    using Found = std::vector<CustomTheme>;
    return inTransaction<Found>(Transaction::Kind::Read, [&] {
        Statement query = db_.prepare(
            "SELECT id, name, setting, mood, picture, deleted FROM themes ORDER BY id");
        Found themes;
        while (query.step()) {
            themes.push_back({query.integer(0), query.text(1), query.text(2), query.text(3),
                              query.text(4), query.integer(5) != 0});
        }
        return Result<Found, RepoError>::success(std::move(themes));
    });
}

Result<int64_t, RepoError> SqliteStoryRepository::deleteTheme(int64_t theme_id) {
    return deleteInTransaction([&] {
        db_.prepare("UPDATE themes SET deleted = 1 WHERE id = ? AND deleted = 0")
            .bind(theme_id)
            .run();
        if (!db_.changes()) return failure(RepoError::NotFound, "Theme not found");
        purgeThemes(db_);
        return success(theme_id);
    });
}

// -----------------------------------------------------------------------------
// Story lifecycle
// -----------------------------------------------------------------------------

Result<int64_t, RepoError> SqliteStoryRepository::createDraftStory(
    int64_t child_id,
    const std::string& theme,
    const std::string& generation_model,
    const std::string& prompt_version,
    const DraftOrigin& origin) {
    if (theme.empty()) {
        return failure(RepoError::ConstraintViolation, "No theme");
    }

    // An unknown child breaks the foreign key: ConstraintViolation
    return inTransaction<int64_t>(Transaction::Kind::Write, [&] {
        const std::string now = currentUtcTimestamp();
        db_.prepare("INSERT INTO stories (child_id, theme, status, generation_model, "
                    "prompt_version, created_at, updated_at) VALUES (?, ?, ?, ?, ?, ?, ?)")
            .bind(child_id)
            .bind(theme)
            .bind(toString(StoryStatus::DRAFT))
            .bind(generation_model)
            .bind(prompt_version)
            .bind(now)
            .bind(now)
            .run();
        const int64_t id = db_.lastInsertId();
        db_.prepare("INSERT INTO story_features (story_id, child_id, theme, source, "
                    "suggested_problem, suggested_friend, explored, created_at) "
                    "VALUES (?, ?, ?, ?, ?, ?, ?, ?)")
            .bind(id)
            .bind(child_id)
            .bind(theme)
            .bind(origin.source)
            .bind(origin.suggested_problem)
            .bind(origin.suggested_friend)
            .bind(origin.explored ? 1 : 0)
            .bind(now)
            .run();
        return success(id);
    });
}

Result<int64_t, RepoError> SqliteStoryRepository::commitStage1(
    int64_t story_id, const Stage1Payload& payload, const std::string& model) {
    if (!repository_rules::isStorable(payload)) {
        return failure(RepoError::ConstraintViolation, "Incomplete introduction");
    }

    return inTransaction<int64_t>(Transaction::Kind::Write, [&] {
        const auto status = statusOf(db_, story_id);
        if (!status) return failure(RepoError::NotFound, "Story not found");
        if (*status != StoryStatus::DRAFT) return failure(RepoError::InvalidState, "Invalid state");

        insertChapters(db_, story_id, payload.chapters);
        db_.prepare("INSERT INTO interactions (story_id, question, choices_json) "
                    "VALUES (?, ?, ?)")
            .bind(story_id)
            .bind(payload.interaction.prompt)
            .bind(choicesToJson(payload.interaction.choices).dump())
            .run();
        db_.prepare("UPDATE stories SET title = ?, characters_json = ?, summary = ?, "
                    "story_state_json = ?, status = ?, generation_model = ?, "
                    "last_error = '', updated_at = ? WHERE id = ?")
            .bind(payload.title)
            .bind(json(payload.characters).dump())
            .bind(payload.summary)
            .bind(payload.story_state.dump())
            .bind(toString(StoryStatus::WAITING_FOR_CHOICE))
            .bind(model)
            .bind(currentUtcTimestamp())
            .bind(story_id)
            .run();
        db_.prepare("UPDATE story_features SET problem_kind = ?, friend_kind = ? "
                    "WHERE story_id = ?")
            .bind(payload.problem_kind)
            .bind(payload.friend_kind)
            .bind(story_id)
            .run();
        return success(story_id);
    });
}

Result<int64_t, RepoError> SqliteStoryRepository::commitChoiceSelection(
    int64_t story_id, const std::string& selected_choice_id) {
    return inTransaction<int64_t>(Transaction::Kind::Write, [&] {
        const auto status = statusOf(db_, story_id);
        if (!status) return failure(RepoError::NotFound, "Story not found");
        if (*status != StoryStatus::WAITING_FOR_CHOICE) {
            return failure(RepoError::InvalidState, "Invalid state");
        }

        Statement query = db_.prepare("SELECT choices_json FROM interactions WHERE story_id = ?");
        query.bind(story_id);
        if (!query.step()) return failure(RepoError::NotFound, "No interaction");

        const auto choices = choicesFromJson(query.text(0));
        const bool offered = std::any_of(choices.begin(), choices.end(), [&](const Choice& c) {
            return c.choice_id == selected_choice_id;
        });
        if (!offered) return failure(RepoError::ConstraintViolation, "Unknown choice");

        db_.prepare("UPDATE interactions SET selected_choice_id = ? WHERE story_id = ?")
            .bind(selected_choice_id)
            .bind(story_id)
            .run();
        db_.prepare("UPDATE stories SET status = ?, updated_at = ? WHERE id = ?")
            .bind(toString(StoryStatus::STAGE2_GENERATING))
            .bind(currentUtcTimestamp())
            .bind(story_id)
            .run();
        return success(story_id);
    });
}

Result<int64_t, RepoError> SqliteStoryRepository::commitStage2(
    int64_t story_id, const Stage2Payload& payload, const std::string& model) {
    if (!repository_rules::isStorable(payload)) {
        return failure(RepoError::ConstraintViolation, "Incomplete continuation");
    }

    return inTransaction<int64_t>(Transaction::Kind::Write, [&] {
        const auto status = statusOf(db_, story_id);
        if (!status) return failure(RepoError::NotFound, "Story not found");
        if (*status != StoryStatus::STAGE2_GENERATING) {
            return failure(RepoError::InvalidState, "Invalid state");
        }

        // The primary key rejects a chapter that is already there
        insertChapters(db_, story_id, payload.chapters);
        db_.prepare("UPDATE stories SET summary = ?, story_state_json = ?, ending = ?, "
                    "status = ?, continuation_model = ?, last_error = '', updated_at = ?, "
                    "last_page = ?, last_read_at = ? WHERE id = ?")
            .bind(payload.summary)
            .bind(payload.story_state.dump())
            .bind(payload.ending)
            .bind(toString(StoryStatus::COMPLETED))
            .bind(model)
            .bind(currentUtcTimestamp())
            .bind(static_cast<int>(kChaptersPerStage))
            .bind(currentUtcTimestamp())
            .bind(story_id)
            .run();
        return success(story_id);
    });
}

Result<int64_t, RepoError> SqliteStoryRepository::endGeneration(
    int64_t story_id, StoryStatus end, const std::string& error) {
    return inTransaction<int64_t>(Transaction::Kind::Write, [&] {
        const auto status = statusOf(db_, story_id);
        if (!status) return failure(RepoError::NotFound, "Story not found");
        if (*status != StoryStatus::DRAFT && *status != StoryStatus::STAGE2_GENERATING) {
            return failure(RepoError::InvalidState, "Invalid state");
        }

        db_.prepare("UPDATE stories SET status = ?, last_error = ?, "
                    "retry_count = retry_count + 1, updated_at = ? WHERE id = ?")
            .bind(toString(end))
            .bind(error)
            .bind(currentUtcTimestamp())
            .bind(story_id)
            .run();
        return success(story_id);
    });
}

Result<int64_t, RepoError> SqliteStoryRepository::recordFailure(
    int64_t story_id, const std::string& error) {
    return endGeneration(story_id, StoryStatus::FAILED, error);
}

Result<int64_t, RepoError> SqliteStoryRepository::recordBlocked(
    int64_t story_id, const std::string& error) {
    return endGeneration(story_id, StoryStatus::BLOCKED, error);
}

Result<int64_t, RepoError> SqliteStoryRepository::retryStory(int64_t story_id) {
    return inTransaction<int64_t>(Transaction::Kind::Write, [&] {
        const auto status = statusOf(db_, story_id);
        if (!status) return failure(RepoError::NotFound, "Story not found");
        if (*status != StoryStatus::FAILED) {
            return failure(RepoError::InvalidState, "Invalid state");
        }

        Statement query = db_.prepare(
            "SELECT 1 FROM interactions WHERE story_id = ? AND selected_choice_id IS NOT NULL");
        query.bind(story_id);
        const StoryStatus next =
            query.step() ? StoryStatus::STAGE2_GENERATING : StoryStatus::DRAFT;

        db_.prepare("UPDATE stories SET status = ?, updated_at = ? WHERE id = ?")
            .bind(toString(next))
            .bind(currentUtcTimestamp())
            .bind(story_id)
            .run();
        return success(story_id);
    });
}

// -----------------------------------------------------------------------------
// Queries and library
// -----------------------------------------------------------------------------

Result<int64_t, RepoError> SqliteStoryRepository::setFavourite(int64_t story_id, bool favourite) {
    return inTransaction<int64_t>(Transaction::Kind::Write, [&] {
        db_.prepare("UPDATE stories SET favourite = ? WHERE id = ?")
            .bind(favourite ? 1 : 0)
            .bind(story_id)
            .run();
        if (!db_.changes()) return failure(RepoError::NotFound, "Story not found");
        db_.prepare("UPDATE story_features SET favourite = ? WHERE story_id = ?")
            .bind(favourite ? 1 : 0)
            .bind(story_id)
            .run();
        return success(story_id);
    });
}

Result<std::optional<StoryFeatures>, RepoError> SqliteStoryRepository::getFeatures(
    int64_t story_id) const {
    using Found = std::optional<StoryFeatures>;
    return inTransaction<Found>(Transaction::Kind::Read, [&] {
        Statement query = db_.prepare(
            "SELECT " FEATURE_COLUMNS " FROM story_features WHERE story_id = ?");
        query.bind(story_id);
        auto found = readFeatures(query);
        return Result<Found, RepoError>::success(
            found.empty() ? Found{} : Found{std::move(found.front())});
    });
}

Result<std::vector<StoryFeatures>, RepoError> SqliteStoryRepository::listFeatures(
    int64_t child_id) const {
    using Found = std::vector<StoryFeatures>;
    return inTransaction<Found>(Transaction::Kind::Read, [&] {
        Statement query = db_.prepare("SELECT " FEATURE_COLUMNS " FROM story_features "
                                      "WHERE child_id = ? ORDER BY story_id");
        query.bind(child_id);
        return Result<Found, RepoError>::success(readFeatures(query));
    });
}

Result<int64_t, RepoError> SqliteStoryRepository::setRating(int64_t story_id,
                                                            const std::string& rating) {
    return inTransaction<int64_t>(Transaction::Kind::Write, [&] {
        db_.prepare("UPDATE story_features SET rating = ? WHERE story_id = ?")
            .bind(rating)
            .bind(story_id)
            .run();
        return db_.changes() ? success(story_id)
                             : failure(RepoError::NotFound, "Story not found");
    });
}

Result<int64_t, RepoError> SqliteStoryRepository::addFinish(int64_t story_id) {
    // Saved as the last page is turned, while the reader waits
    return inTransaction<int64_t>(Transaction::Kind::QuickWrite, [&] {
        db_.prepare("UPDATE story_features SET finishes = finishes + 1 WHERE story_id = ?")
            .bind(story_id)
            .run();
        return db_.changes() ? success(story_id)
                             : failure(RepoError::NotFound, "Story not found");
    });
}

Result<int64_t, RepoError> SqliteStoryRepository::forgetStory(int64_t story_id) {
    return deleteInTransaction([&] {
        db_.prepare("DELETE FROM story_features WHERE story_id = ?").bind(story_id).run();
        return success(story_id);
    });
}

Result<int64_t, RepoError> SqliteStoryRepository::setLastPage(int64_t story_id, int page) {
    if (page < 0 || page >= static_cast<int>(2 * kChaptersPerStage)) {
        return failure(RepoError::ConstraintViolation, "No such page");
    }
    // Saved at every page turn, while the reader waits
    return inTransaction<int64_t>(Transaction::Kind::QuickWrite, [&] {
        db_.prepare("UPDATE stories SET last_page = ?, last_read_at = ? WHERE id = ?")
            .bind(page)
            .bind(currentUtcTimestamp())
            .bind(story_id)
            .run();
        return db_.changes() ? success(story_id)
                             : failure(RepoError::NotFound, "Story not found");
    });
}

Result<int64_t, RepoError> SqliteStoryRepository::deleteStory(int64_t story_id) {
    // Chapters and the question go with it (ON DELETE CASCADE)
    return deleteInTransaction([&] {
        db_.prepare("DELETE FROM stories WHERE id = ?").bind(story_id).run();
        if (!db_.changes()) return failure(RepoError::NotFound, "Story not found");
        purgeThemes(db_);
        return success(story_id);
    });
}

// -----------------------------------------------------------------------------
// Token usage
// -----------------------------------------------------------------------------

Result<int64_t, RepoError> SqliteStoryRepository::recordUsage(const UsageRecord& record) {
    return inTransaction<int64_t>(Transaction::Kind::QuickWrite, [&] {
        db_.prepare("INSERT INTO usage_log (story_id, stage, draft, role, model, input_tokens, "
                    "cached_tokens, output_tokens, thought_tokens, created_at) "
                    "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)")
            .bind(record.story_id)
            .bind(record.stage)
            .bind(record.draft)
            .bind(std::string(record.role == UsageRole::Judge ? "judge" : "writer"))
            .bind(record.tokens.model)
            .bind(record.tokens.input_tokens)
            .bind(record.tokens.cached_tokens)
            .bind(record.tokens.output_tokens)
            .bind(record.tokens.thought_tokens)
            .bind(currentUtcTimestamp())
            .run();
        return success(db_.lastInsertId());
    });
}

Result<std::vector<UsageSum>, RepoError> SqliteStoryRepository::getStoryUsage(
    int64_t story_id) const {
    using Found = std::vector<UsageSum>;
    return inTransaction<Found>(Transaction::Kind::Read, [&] {
        Statement query = db_.prepare(
            "SELECT stage, role, model, " USAGE_SUMS " WHERE story_id = ? "
            "GROUP BY stage, role, model ORDER BY stage, role DESC, model");
        query.bind(story_id);
        return Result<Found, RepoError>::success(readUsage(query));
    });
}

Result<std::vector<UsageSum>, RepoError> SqliteStoryRepository::getTotalUsage() const {
    using Found = std::vector<UsageSum>;
    return inTransaction<Found>(Transaction::Kind::Read, [&] {
        Statement query = db_.prepare(
            "SELECT 0, role, model, " USAGE_SUMS " GROUP BY role, model "
            "ORDER BY role DESC, model");
        return Result<Found, RepoError>::success(readUsage(query));
    });
}

Result<std::optional<Story>, RepoError> SqliteStoryRepository::getStoryById(
    int64_t story_id) const {
    using Found = std::optional<Story>;
    return inTransaction<Found>(Transaction::Kind::Read, [&] {
        Statement query = db_.prepare(
            "SELECT child_id, theme, title, status, summary, story_state_json, "
            "characters_json, ending, generation_model, continuation_model, prompt_version, "
            "retry_count, last_error, created_at, updated_at, last_page FROM stories "
            "WHERE id = ?");
        query.bind(story_id);
        if (!query.step()) {
            return Result<Found, RepoError>::success(std::nullopt);
        }

        Story story;
        story.story_id = story_id;
        story.child_id = query.integer(0);
        story.theme_id = query.text(1);
        story.title = query.text(2);
        story.status = storyStatusFromString(query.text(3)).value();
        story.summary = query.text(4);
        story.story_state = json::parse(query.text(5));
        story.characters = charactersFromJson(query.text(6));
        story.ending = query.optionalText(7);
        story.generation_model = query.text(8);
        story.continuation_model = query.text(9);
        story.prompt_version = query.text(10);
        story.retry_count = static_cast<int>(query.integer(11));
        story.last_error = query.text(12);
        story.created_at = query.text(13);
        story.updated_at = query.text(14);
        story.last_page = static_cast<int>(query.integer(15));

        Statement chapters = db_.prepare(
            "SELECT chapter_number, title, paragraphs_json FROM chapters "
            "WHERE story_id = ? ORDER BY chapter_number");
        chapters.bind(story_id);
        while (chapters.step()) {
            story.chapters.push_back(
                {static_cast<int>(chapters.integer(0)), chapters.text(1),
                 json::parse(chapters.text(2)).get<std::vector<std::string>>()});
        }

        Statement interaction = db_.prepare(
            "SELECT question, choices_json, selected_choice_id FROM interactions "
            "WHERE story_id = ?");
        interaction.bind(story_id);
        if (interaction.step()) {
            story.interaction =
                Interaction{interaction.text(0), choicesFromJson(interaction.text(1))};
            story.selected_choice_id = interaction.optionalText(2);
        }

        return Result<Found, RepoError>::success(std::move(story));
    });
}

Result<std::vector<StorySummary>, RepoError> SqliteStoryRepository::getCompletedStoriesByChild(
    int64_t child_id) const {
    using Found = std::vector<StorySummary>;
    return inTransaction<Found>(Transaction::Kind::Read, [&] {
        // Most recently finished first
        Statement query = db_.prepare(
            "SELECT " SUMMARY_COLUMNS " FROM stories WHERE child_id = ? AND status = 'COMPLETED' "
            "ORDER BY updated_at DESC, id DESC");
        query.bind(child_id);
        return Result<Found, RepoError>::success(readSummaries(query));
    });
}

Result<std::vector<StorySummary>, RepoError> SqliteStoryRepository::getRecoverableStories(
    int64_t child_id) const {
    using Found = std::vector<StorySummary>;
    return inTransaction<Found>(Transaction::Kind::Read, [&] {
        Statement query = db_.prepare(
            "SELECT " SUMMARY_COLUMNS " FROM stories WHERE child_id = ? AND status IN "
            "('DRAFT', 'WAITING_FOR_CHOICE', 'STAGE2_GENERATING', 'FAILED') ORDER BY id");
        query.bind(child_id);
        return Result<Found, RepoError>::success(readSummaries(query));
    });
}

}  // namespace littletales
