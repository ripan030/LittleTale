#include "app/app_context.h"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>

#include "llm/dummy_llm_provider.h"
#include "llm/llm_provider_factory.h"
#include "llm/logging_llm_provider.h"
#include "llm/story_schemas.h"
#include "profile/profile_loader.h"
#include "repository/sqlite_story_repo.h"

namespace littletales {

namespace {

std::string environment(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

std::chrono::milliseconds parseDelay(const std::string& value) {
    // Nine digits always fit in a long
    if (value.size() > 9 || value.find_first_not_of("0123456789") != std::string::npos) {
        throw std::runtime_error(
            "LITTLETALES_DUMMY_DELAY_MS must be a whole number of milliseconds.");
    }
    return std::chrono::milliseconds(value.empty() ? 0 : std::stol(value));
}

// Follows the XDG base directory rules, which ignore a relative XDG_DATA_HOME
std::string defaultDatabasePath() {
    std::string data = environment("XDG_DATA_HOME");
    if (data.empty() || data.front() != '/') {
        const std::string home = environment("HOME");
        if (home.empty()) {
            throw std::runtime_error("Set HOME or LITTLETALES_DB so stories can be saved.");
        }
        data = home + "/.local/share";
    }
    return data + "/littletales/littletales.db";
}

}  // namespace

AppOptions optionsFromEnvironment(bool use_dummy) {
    AppOptions options;
    options.root_dir = PROJECT_ROOT_DIR;
    options.use_dummy = use_dummy;
    options.api_key = environment("GEMINI_API_KEY");
    // Optional: try another primary model. The fallback model stays the same.
    const std::string model = environment("GEMINI_MODEL");
    options.model = model.empty() ? kPrimaryGeminiModel : model;
    options.dummy_delay = parseDelay(environment("LITTLETALES_DUMMY_DELAY_MS"));
    options.llm_log_path = environment("LITTLETALES_LLM_LOG");
    options.db_path = environment("LITTLETALES_DB");
    if (options.db_path.empty() && !use_dummy) {
        options.db_path = defaultDatabasePath();
    }
    return options;
}

AppContext::AppContext(const AppOptions& options, const Log& log) {
    const auto note = [&log](const std::string& line) {
        if (log) log(line);
    };

    note(std::string("[Mode] ") + (options.use_dummy ? "Mock Provider" : "Gemini Provider"));
    if (!options.use_dummy && options.api_key.empty()) {
        throw std::runtime_error("Error: GEMINI_API_KEY environment variable is not set.");
    }

    // The one place that picks the storage
    if (options.db_path.empty()) {
        repository_ = std::make_unique<SqliteStoryRepository>(":memory:");
    } else {
        note("[Library] " + options.db_path);
        repository_ = std::make_unique<SqliteStoryRepository>(options.db_path);
    }

    config_ = std::make_unique<StoryConfig>(options.root_dir + "/config");
    const auto loaded = config_->load();
    if (!loaded.ok) {
        throw std::runtime_error("Failed to load theme/recipe configuration: " + loaded.message);
    }

    // Without it the app works; only the suggestions are missing
    const auto recommending =
        recommender::loadConfig(options.root_dir + "/config/recommender.json");
    if (recommending.ok) recommender_ = recommending.value;
    else note("[Suggestions off] " + recommending.message);

    const StorySchemaSet schemas = StorySchemaSet::loadFromFiles(
        options.root_dir + "/config/stage1_gemini_schema.json",
        options.root_dir + "/config/stage2_gemini_schema.json");
    validator_ = std::make_unique<StoryValidator>(schemas.stage1_schema, schemas.stage2_schema);

    const auto existing = repository_->getDefaultChildProfile();
    if (!existing.ok) {
        throw std::runtime_error("Failed to read the saved child profile: " + existing.message);
    }
    if (existing.value) {
        child_ = *existing.value;
    } else if (options.seed_profile) {
        const auto profile = loadProfile(options.root_dir + "/config/child.json");
        if (!profile.ok) {
            throw std::runtime_error("Invalid child profile: " + profile.message);
        }
        child_ = profile.value;
        const auto saved = repository_->saveChildProfile(child_);
        if (!saved.ok) {
            throw std::runtime_error("Failed to save the child profile: " + saved.message);
        }
        child_.id = saved.value;
    }

    if (options.use_dummy) {
        llm_ = std::make_unique<DummyLLMProvider>(options.dummy_delay);
    } else {
        llm_ = createLLMProvider(ProviderType::GEMINI, schemas, options.api_key, options.model);
    }
    note("[Model] " + llm_->modelName());

    const scoring::ScoringConfig scoring =
        scoring::loadScoringConfig(options.root_dir + "/config/scoring.json");
    if (scoring.enabled) {
        if (options.use_dummy) {
            judge_ = std::make_unique<scoring::DummyJudge>();
        } else {
            judge_ = std::make_unique<scoring::DecisionJudge>(
                options.api_key, scoring.judge_model, scoring.judge_timeout);
        }
    }
    note("[Scoring] " + (judge_ ? judge_->modelName() : std::string("off")));

    if (!options.llm_log_path.empty()) {
        std::shared_ptr<std::ostream> out;
        if (options.llm_log_path == "-") {
            out = std::make_shared<std::ostream>(std::cerr.rdbuf());
        } else {
            out = std::make_shared<std::ofstream>(options.llm_log_path, std::ios::app);
        }
        if (!*out) {
            throw std::runtime_error("Cannot write the LLM log: " + options.llm_log_path);
        }
        if (judge_) {
            judge_ = std::make_unique<scoring::LoggingJudge>(std::move(judge_), out);
        }
        llm_ = std::make_unique<LoggingLLMProvider>(std::move(llm_), std::move(out));
        note("[LLM log] " + options.llm_log_path);
    }

    prompts_ = std::make_unique<PromptBuilder>(options.root_dir + "/prompts",
                                               config_->getStoryRecipe());
    manager_ = std::make_unique<StoryManager>(*repository_, *llm_, *validator_,
                                              *prompts_, *config_, judge_.get(), scoring);
}

}  // namespace littletales
