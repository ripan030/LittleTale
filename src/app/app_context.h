#pragma once

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "config/story_config.h"
#include "llm/curl_session.h"
#include "llm/llm_provider.h"
#include "profile/profile_types.h"
#include "recommend/config.h"
#include "prompt/prompt_builder.h"
#include "repository/story_repository.h"
#include "scoring/story_judge.h"
#include "story/story_manager.h"
#include "validation/story_validator.h"

namespace littletales {

struct AppOptions {
    std::string root_dir;  // Holds config/ and prompts/
    bool use_dummy = false;
    std::string api_key;
    std::string model;                        // Primary Gemini model
    std::chrono::milliseconds dummy_delay{0};  // Makes the mock slow, like a real model
    std::string db_path;                       // Story library; empty keeps it in memory
    std::string llm_log_path;                  // Prompts and replies; empty logs none
    // With no profile saved, take one from config/child.json. A front end that
    // can create profiles turns this off.
    bool seed_profile = true;
};

// Reads GEMINI_API_KEY, GEMINI_MODEL, LITTLETALES_DUMMY_DELAY_MS,
// LITTLETALES_LLM_LOG and LITTLETALES_DB. Without LITTLETALES_DB, stories are
// kept in the user's data directory, or only in memory with the mock so that it
// never adds to them.
// Throws std::runtime_error if the delay is not a number or there is nowhere to
// keep the stories.
AppOptions optionsFromEnvironment(bool use_dummy);

// Everything behind the UI, built the same way for every front end. Create it
// on the main thread, before any other thread starts.
class AppContext {
public:
    using Log = std::function<void(const std::string&)>;

    // Throws std::exception, with a message to show, if the app cannot start.
    explicit AppContext(const AppOptions& options, const Log& log = {});

    AppContext(const AppContext&) = delete;
    AppContext& operator=(const AppContext&) = delete;

    StoryManager& manager() { return *manager_; }
    IStoryRepository& repository() { return *repository_; }
    const StoryConfig& config() const { return *config_; }
    // Empty if config/recommender.json cannot be used
    const std::optional<recommender::Config>& recommender() const { return recommender_; }
    // The first saved profile; its ID is 0 if there is none
    const ChildProfile& child() const { return child_; }

private:
    // Each member may use the ones above it
    const CurlSession curl_;
    std::unique_ptr<IStoryRepository> repository_;
    std::unique_ptr<StoryConfig> config_;
    std::unique_ptr<StoryValidator> validator_;
    ChildProfile child_;
    std::optional<recommender::Config> recommender_;
    std::unique_ptr<ILLMProvider> llm_;
    std::unique_ptr<scoring::IStoryJudge> judge_;  // Empty with scoring off
    std::unique_ptr<PromptBuilder> prompts_;
    std::unique_ptr<StoryManager> manager_;
};

}  // namespace littletales
