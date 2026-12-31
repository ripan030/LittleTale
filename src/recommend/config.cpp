#include "recommend/config.h"

#include <fstream>

#include <nlohmann/json.hpp>

namespace littletales::recommender {

Result<Config, ConfigFault> loadConfig(const std::string& path) {
    using Loaded = Result<Config, ConfigFault>;
    std::ifstream file(path);
    if (!file) return Loaded::failure(ConfigFault::Invalid, "Cannot open " + path);
    try {
        const auto json = nlohmann::json::parse(file);
        Config config;
        config.problem_kinds = json.at("problem_kinds").get<std::vector<std::string>>();
        config.friend_kinds = json.at("friend_kinds").get<std::vector<std::string>>();
        config.theme_friends =
            json.at("theme_friends").get<std::map<std::string, std::vector<std::string>>>();
        config.explore_one_in = json.at("explore_one_in").get<int>();
        config.recent_stories = json.at("recent_stories").get<int>();
        const std::string scorer = json.value("scorer", "counting");
        if (scorer == "logistic") {
            config.scorer = ScorerKind::Logistic;
        } else if (scorer == "blend") {
            config.scorer = ScorerKind::Blend;
        } else if (scorer != "counting") {
            return Loaded::failure(ConfigFault::Invalid,
                                   "Unknown scorer \"" + scorer + "\" in " + path +
                                       ": use counting, logistic or blend");
        }
        if (config.problem_kinds.empty() || config.friend_kinds.empty() ||
            config.explore_one_in < 0 || config.recent_stories < 0) {
            return Loaded::failure(ConfigFault::Invalid, "Unusable settings in " + path);
        }
        return Loaded::success(std::move(config));
    } catch (const nlohmann::json::exception& e) {
        return Loaded::failure(ConfigFault::Invalid, "Invalid " + path + ": " + e.what());
    }
}

}  // namespace littletales::recommender
