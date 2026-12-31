#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace littletales {

// The story shape that the schemas, prompts and storage are all written for.
inline constexpr int kChaptersPerStage = 2;
inline constexpr int kChoicesPerStory = 2;

enum class StoryStatus {
    DRAFT,              // Stage 1 not finished
    WAITING_FOR_CHOICE,
    STAGE2_GENERATING,
    COMPLETED,
    FAILED,
    BLOCKED             // Stopped by the safety filter; never sent again
};

inline std::string toString(StoryStatus status) {
    switch (status) {
        case StoryStatus::DRAFT:              return "DRAFT";
        case StoryStatus::WAITING_FOR_CHOICE: return "WAITING_FOR_CHOICE";
        case StoryStatus::STAGE2_GENERATING:  return "STAGE2_GENERATING";
        case StoryStatus::COMPLETED:          return "COMPLETED";
        case StoryStatus::FAILED:             return "FAILED";
        case StoryStatus::BLOCKED:            return "BLOCKED";
    }
    return "UNKNOWN";
}

inline std::optional<StoryStatus> storyStatusFromString(const std::string& str) {
    if (str == "DRAFT")              return StoryStatus::DRAFT;
    if (str == "WAITING_FOR_CHOICE") return StoryStatus::WAITING_FOR_CHOICE;
    if (str == "STAGE2_GENERATING")  return StoryStatus::STAGE2_GENERATING;
    if (str == "COMPLETED")          return StoryStatus::COMPLETED;
    if (str == "FAILED")             return StoryStatus::FAILED;
    if (str == "BLOCKED")            return StoryStatus::BLOCKED;
    return std::nullopt;
}

// schema: characters[] { name, description }
struct Character {
    std::string name;
    std::string description;
};

// schema: chapters[] { chapter_number, title, paragraphs[] }
struct Chapter {
    int chapter_number = 0;
    std::string title;
    std::vector<std::string> paragraphs;
};

// schema: choices[].branch_outline { events[], ending_direction }
struct BranchOutline {
    std::vector<std::string> events;
    std::string ending_direction;
};

// schema: interaction.choices[] { id, text, picture, branch_outline }
struct Choice {
    std::string choice_id;        // <- "id"
    std::string label;            // <- "text"
    BranchOutline branch_outline; // <- "branch_outline"
    std::string picture;          // <- "picture"; empty in stories saved before it
};

// schema: interaction { question, choices[] }
struct Interaction {
    std::string prompt;           // <- "question"
    std::vector<Choice> choices;
};

struct Stage1Payload {
    std::string title;
    std::vector<Character> characters;
    std::vector<Chapter> chapters;
    Interaction interaction;
    std::string summary;          // <- "story_summary"
    nlohmann::json story_state = nlohmann::json::object();
    std::string problem_kind;     // <- "plan.problem_kind"
    std::string friend_kind;      // <- "plan.friend_kind"
};

struct Stage2Payload {
    std::vector<Chapter> chapters;
    std::string ending;           // <- "ending.description"
    std::string summary;          // <- "story_summary"
    nlohmann::json story_state = nlohmann::json::object();
};

struct Story {
    int64_t story_id = 0;
    int64_t child_id = 0;
    std::string theme_id;
    std::string title;
    StoryStatus status = StoryStatus::DRAFT;
    std::vector<Chapter> chapters;
    std::optional<Interaction> interaction;
    std::optional<std::string> selected_choice_id;
    std::optional<std::string> ending;
    std::string summary;
    nlohmann::json story_state = nlohmann::json::object();
    int retry_count = 0;
    std::string last_error;
    std::string created_at;
    std::string updated_at;
    int last_page = 0;               // Chapter index last read; 0 is the first
    std::string generation_model;    // Answered Stage 1
    std::string continuation_model;  // Answered Stage 2
    std::string prompt_version;
    std::vector<Character> characters;

    // The chosen entry of `interaction`, or nullptr before a choice is made.
    const Choice* selectedChoice() const {
        if (interaction && selected_choice_id) {
            for (const auto& choice : interaction->choices) {
                if (choice.choice_id == *selected_choice_id) {
                    return &choice;
                }
            }
        }
        return nullptr;
    }
};

// Serialize DTOs back to schema shape (used when building the Stage 2 prompt).
inline void to_json(nlohmann::json& j, const Character& c) {
    j = {{"name", c.name}, {"description", c.description}};
}

inline void to_json(nlohmann::json& j, const Chapter& ch) {
    std::string content;
    for (size_t i = 0; i < ch.paragraphs.size(); ++i) {
        if (i) content += "\n\n";
        content += ch.paragraphs[i];
    }
    j = {{"chapter_number", ch.chapter_number}, {"title", ch.title}, {"content", content}};
}

inline void to_json(nlohmann::json& j, const BranchOutline& b) {
    j = {{"events", b.events}, {"ending_direction", b.ending_direction}};
}

} // namespace littletales
