#pragma once

#include <map>
#include <string>
#include <vector>

#include "common/result.h"

namespace littletales::recommender {

// How ideas are scored
enum class ScorerKind { Counting, Logistic, Blend };

// config/recommender.json
struct Config {
    std::vector<std::string> problem_kinds;
    std::vector<std::string> friend_kinds;
    // The friends that suit a theme. A theme not listed allows them all.
    std::map<std::string, std::vector<std::string>> theme_friends;
    int explore_one_in = 4;  // How often to pick at random; 0 is never
    int recent_stories = 3;  // Their problems and friends are not repeated
    ScorerKind scorer = ScorerKind::Counting;  // "scorer", which may be left out
};

enum class ConfigFault { None, Invalid };

// The message says why the file cannot be used
Result<Config, ConfigFault> loadConfig(const std::string& path);

}  // namespace littletales::recommender
