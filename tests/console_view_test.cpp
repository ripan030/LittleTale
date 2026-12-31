#include <gtest/gtest.h>
#include "console/console_view.h"

#include <sstream>
#include <vector>

using namespace littletales;

namespace {

class RecordingActions : public IUserActions {
public:
    void startStory(const std::string& id) override { calls.push_back("start " + id); }
    void openStory(int64_t id) override { calls.push_back("open " + std::to_string(id)); }
    void next() override { calls.push_back("next"); }
    void back() override { calls.push_back("back"); }
    void choose(const std::string& id) override { calls.push_back("choose " + id); }
    void retry() override { calls.push_back("retry"); }
    void goHome() override { calls.push_back("home"); }
    void setFavourite(int64_t, bool) override { calls.push_back("favourite"); }
    void deleteStory(int64_t) override { calls.push_back("delete"); }

    std::vector<std::string> calls;
};

using Calls = std::vector<std::string>;

}  // namespace

TEST(ConsoleViewTest, HomeNumbersRunAcrossAllThreeLists) {
    std::ostringstream out;
    ConsoleView view(out, false);
    RecordingActions actions;
    view.showHome({"Tanaya", {{"forest", "Garden"}}, {{7, "Done"}}, {{9, "Half"}}});

    for (const char* line : {"1", " 2 ", "3", "4", "0", "x", ""}) {
        EXPECT_TRUE(view.handleLine(line, actions));
    }
    EXPECT_EQ(actions.calls, (Calls{"start forest", "open 9", "open 7"}));
    EXPECT_FALSE(view.handleLine("Q", actions));
}

TEST(ConsoleViewTest, KeysDependOnTheScreen) {
    std::ostringstream out;
    ConsoleView view(out, false);
    RecordingActions actions;

    view.showPage({"T", "C", {"text"}, 1});
    view.handleLine("p", actions);  // Nothing to go back to
    view.showPage({"T", "C", {"text"}, 2, true});
    for (const char* line : {"", "p", "h", "a"}) view.handleLine(line, actions);
    view.showChoices({"Which?", {{"A", "one"}, {"B", "two"}}});
    for (const char* line : {"", "p", "z"}) view.handleLine(line, actions);
    view.handleLine(" B ", actions);  // Choice B, not a command
    view.showChoices({"Which?", {{"A", "one"}}});
    view.handleLine("a", actions);
    view.showEnd({"T"});
    view.handleLine("", actions);
    view.showProblem({"Oh no!", false});
    view.handleLine("r", actions);
    view.showProblem({"Oh no!", true});
    view.handleLine("r", actions);
    view.showBusy("Wait");
    view.handleLine("h", actions);

    EXPECT_EQ(actions.calls,
              (Calls{"next", "back", "home", "back", "choose B", "choose A", "home", "retry"}));
}

TEST(ConsoleViewTest, ColourIsOptional) {
    std::ostringstream plain;
    std::ostringstream colour;
    ConsoleView(plain, false).showPage({"T", "C", {"text"}, 1});
    ConsoleView(colour, true).showPage({"T", "C", {"text"}, 1});
    EXPECT_EQ(plain.str().find('\033'), std::string::npos);
    EXPECT_NE(colour.str().find("\033[1;35m=== T ===\033[0m"), std::string::npos);
}

TEST(ConsoleViewTest, StripsControlCharactersFromStoryText) {
    std::ostringstream out;
    ConsoleView(out, false).showPage({"T", "C", {"a\033[2Jb \xE2\x9C\xA8"}, 1});
    EXPECT_NE(out.str().find("a[2Jb \xE2\x9C\xA8"), std::string::npos);
}

TEST(ConsoleViewTest, StripsTheSecondSetOfControlCharacters) {
    std::ostringstream out;
    // U+009B starts a terminal command; U+00A9 next to that range is kept
    ConsoleView(out, false).showPage({"T", "C", {"a\xC2\x9B" "2Jb \xC2\xA9"}, 1});
    EXPECT_NE(out.str().find("a2Jb \xC2\xA9"), std::string::npos);
}

TEST(ConsoleViewTest, DropsTypedAheadInputOnlyAfterBusy) {
    std::ostringstream out;
    int drops = 0;
    ConsoleView view(out, false, [&] { ++drops; });
    view.showBusy("Wait");
    view.showPage({"T", "C", {}, 1});
    view.showPage({"T", "C", {}, 2});
    EXPECT_EQ(drops, 1);
}
