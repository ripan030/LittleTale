#pragma once

#include <functional>
#include <ostream>
#include <string>
#include <vector>

#include "ui/story_view.h"

namespace littletales {

// Draws screens as text and turns typed lines into actions.
class ConsoleView final : public IStoryView {
public:
    // `discard_input` drops keys typed while a story was being written.
    ConsoleView(std::ostream& out, bool colour, std::function<void()> discard_input = {});

    void showHome(const HomeScreen& screen) override;
    void showBusy(const std::string& message, bool can_cancel = false) override;
    void showPage(const PageScreen& screen) override;
    void showChoices(const ChoiceScreen& screen) override;
    void showEnd(const EndScreen& screen) override;
    void showProblem(const ProblemScreen& screen) override;

    // Returns false when the user quits.
    bool handleLine(const std::string& line, IUserActions& actions);

private:
    void enter(ScreenId screen);
    void text(const char* style, const std::string& value);
    void prompt();

    std::ostream& out_;
    const bool colour_;
    const std::function<void()> discard_input_;

    ScreenId screen_ = ScreenId::Busy;
    HomeScreen home_;
    std::vector<std::string> choice_ids_;
    bool can_retry_ = false;
    bool can_go_back_ = false;
};

}  // namespace littletales
