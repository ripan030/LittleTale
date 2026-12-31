#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "config/custom_theme.h"

// What a view is given to draw. All strings are UTF-8.
namespace littletales {

// The screens a user can be on, shared by the presenter and the views
enum class ScreenId { Profiles, Home, Busy, Page, Choices, End, Problem };

struct ThemeCard {
    std::string id;
    std::string name;
};

struct StoryCard {
    int64_t id = 0;
    std::string title;  // Theme name if the story has no title yet
    std::string theme_id;
    std::string updated_at;  // UTC, such as "2026-12-29T10:00:00Z"
    bool favourite = false;
    bool written = false;  // Has chapters to read
    int last_page = 0;     // Chapter index last read; 0 is the first
    std::string last_read_at;  // As updated_at; empty if never read
    std::string rating;        // "loved", "ok", "no" or empty
};

struct ChoiceButton {
    std::string id;
    std::string label;
    std::string picture;  // Picture ID; may be empty
};

struct ProfileCard {
    std::int64_t id = 0;
    std::string name;
    int age = 0;
    std::string language;
    std::string pronoun;
    std::vector<std::string> favourites;
};

// Who the story is for. Empty before the first profile is made.
struct ProfilesScreen {
    std::vector<ProfileCard> profiles;
};

// A story idea offered on Home
struct SuggestionCard {
    std::string theme_id;
    std::string text;
};

struct HomeScreen {
    std::string child_name;
    std::vector<ThemeCard> themes;
    std::vector<StoryCard> finished;
    std::vector<StoryCard> unfinished;
    int chapter_count = 0;  // In a whole story
    std::vector<ProfileCard> profiles{};  // Every child, for Settings
    std::vector<CustomTheme> own_themes{};  // The parent's, deleted ones included
    std::optional<SuggestionCard> suggestion{};
    std::int64_t child_id = 0;  // The current child
};

struct PageScreen {
    std::string story_title;
    std::string chapter_title;
    std::vector<std::string> paragraphs;
    int number = 0;
    bool can_go_back = false;
    std::string theme_id;
    int chapter_count = 0;  // In a whole story
};

struct ChoiceScreen {
    std::string question;
    std::vector<ChoiceButton> choices;
};

struct EndScreen {
    std::string story_title;
    std::int64_t story_id = 0;
    std::string rating;  // As in StoryCard
};

struct ProblemScreen {
    std::string message;  // Friendly text only
    bool can_retry = false;
};

// One model in one role
struct UsageLine {
    int stage = 0;  // 0 when added up over both
    bool checking = false;  // The judge; otherwise the writer
    std::string model;
    std::int64_t input_tokens = 0;
    std::int64_t output_tokens = 0;  // Thinking included
    std::optional<double> cost;      // US dollars; empty without a price
};

struct UsageReport {
    std::vector<UsageLine> lines;
    std::int64_t input_tokens = 0;
    std::int64_t output_tokens = 0;
    std::optional<double> cost;  // Of the lines that have one
    bool unpriced = false;       // Some line has none, so `cost` is at least
    bool partly = false;         // A written half of the story has no record
    std::string prices_date;
};

}  // namespace littletales
