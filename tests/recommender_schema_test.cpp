#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <fstream>
#include <set>
#include <string>

using json = nlohmann::json;

namespace {

json config(const std::string& name) {
    return json::parse(std::ifstream(std::string(PROJECT_ROOT_DIR) + "/config/" + name));
}

}  // namespace

// The writer may only use the tags the recommender knows, and all of them
TEST(RecommenderSchemaTest, TagListsMatchTheWritersSchema) {
    const json lists = config("recommender.json");
    const json plan = config("stage1_gemini_schema.json")["properties"]["plan"]["properties"];
    EXPECT_EQ(plan["problem_kind"]["enum"], lists["problem_kinds"]);
    EXPECT_EQ(plan["friend_kind"]["enum"], lists["friend_kinds"]);

    const std::set<std::string> known = lists["friend_kinds"].get<std::set<std::string>>();
    for (const auto& [theme, friends] : lists["theme_friends"].items()) {
        for (const auto& name : friends) {
            EXPECT_TRUE(known.count(name.get<std::string>())) << theme << ": " << name;
        }
    }
}
