#include "console/console_view.h"

#include <cctype>
#include <utility>

namespace littletales {

namespace {

constexpr const char* kPlain = "";
constexpr const char* kTitle = "\033[1;35m";    // Bold magenta
constexpr const char* kChapter = "\033[1;36m";  // Bold cyan
constexpr const char* kQuestion = "\033[33m";   // Yellow
constexpr const char* kKey = "\033[1;32m";      // Bold green
constexpr const char* kDim = "\033[2m";
constexpr const char* kProblem = "\033[31m";    // Red
constexpr const char* kReset = "\033[0m";

// Story text comes from a model; keep it from sending terminal commands.
std::string printable(const std::string& value) {
    std::string result;
    for (std::size_t i = 0; i < value.size(); ++i) {
        const auto ch = static_cast<unsigned char>(value[i]);
        // U+0080 to U+009F are also controls: C2 80 to C2 9F in UTF-8
        if (ch == 0xC2 && i + 1 < value.size()) {
            const auto after = static_cast<unsigned char>(value[i + 1]);
            if (after >= 0x80 && after <= 0x9F) {
                ++i;
                continue;
            }
        }
        if (ch >= 0x80 || !std::iscntrl(ch) || ch == '\n') {
            result += static_cast<char>(ch);
        }
    }
    return result;
}

// Trimmed and lower case
std::string command(const std::string& line) {
    std::string result;
    for (const unsigned char ch : line) {
        if (!std::isspace(ch)) {
            result += static_cast<char>(std::tolower(ch));
        }
    }
    return result;
}

}  // namespace

ConsoleView::ConsoleView(std::ostream& out, bool colour, std::function<void()> discard_input)
    : out_(out), colour_(colour), discard_input_(std::move(discard_input)) {}

void ConsoleView::enter(ScreenId screen) {
    if (screen_ == ScreenId::Busy && screen != ScreenId::Busy && discard_input_) {
        discard_input_();
    }
    screen_ = screen;
}

void ConsoleView::text(const char* style, const std::string& value) {
    const bool styled = colour_ && *style;
    out_ << (styled ? style : "") << printable(value) << (styled ? kReset : "");
}

void ConsoleView::prompt() {
    std::string hint;
    switch (screen_) {
        case ScreenId::Home:    hint = "Number to pick, q to quit"; break;
        case ScreenId::Page:    hint = can_go_back_ ? "Enter: next, p: previous, h: home"
                                                  : "Enter: next, h: home"; break;
        case ScreenId::Choices:  hint = "Letter to choose, p: previous, h: home"; break;
        case ScreenId::End:     hint = "Enter: home"; break;
        case ScreenId::Problem: hint = can_retry_ ? "r: try again, h: home" : "h: home"; break;
        case ScreenId::Busy:    return;
    }
    text(kDim, "(" + hint + ")");
    out_ << "\n> " << std::flush;
}

void ConsoleView::showHome(const HomeScreen& screen) {
    enter(ScreenId::Home);
    home_ = screen;

    out_ << "\n";
    text(kTitle, "=== Little Tales: hello, " + screen.child_name + "! ===");
    out_ << "\n";

    int number = 0;
    const auto item = [this, &number](const std::string& label) {
        out_ << "  ";
        text(kKey, std::to_string(++number));
        out_ << ". ";
        text(kPlain, label);
        out_ << "\n";
    };
    const auto heading = [this](const std::string& label) {
        out_ << "\n";
        text(kChapter, label);
        out_ << "\n";
    };

    heading("New story");
    for (const auto& theme : screen.themes) item(theme.name);
    if (!screen.unfinished.empty()) {
        heading("Continue");
        for (const auto& story : screen.unfinished) item(story.title);
    }
    if (!screen.finished.empty()) {
        heading("My stories");
        for (const auto& story : screen.finished) item(story.title);
    }
    out_ << "\n";
    prompt();
}

// Nothing is typed while busy here, so there is nothing to offer for cancelling
void ConsoleView::showBusy(const std::string& message, bool) {
    enter(ScreenId::Busy);
    out_ << "\n";
    text(kDim, message);
    out_ << std::endl;  // Visible before a long wait
}

void ConsoleView::showPage(const PageScreen& screen) {
    enter(ScreenId::Page);
    can_go_back_ = screen.can_go_back;
    out_ << "\n";
    text(kTitle, "=== " + screen.story_title + " ===");
    out_ << "\n\n";
    text(kChapter, "Chapter " + std::to_string(screen.number) + ": " + screen.chapter_title);
    out_ << "\n";
    for (const auto& paragraph : screen.paragraphs) {
        text(kPlain, paragraph);
        out_ << "\n\n";
    }
    prompt();
}

void ConsoleView::showChoices(const ChoiceScreen& screen) {
    enter(ScreenId::Choices);
    choice_ids_.clear();
    out_ << "\n";
    text(kQuestion, screen.question);
    out_ << "\n";
    for (const auto& choice : screen.choices) {
        choice_ids_.push_back(choice.id);
        out_ << "  ";
        text(kKey, "[" + choice.id + "]");
        out_ << " ";
        text(kQuestion, choice.label);
        out_ << "\n";
    }
    prompt();
}

void ConsoleView::showEnd(const EndScreen&) {
    enter(ScreenId::End);
    out_ << "\n";
    text(kTitle, "=== The End ===");
    out_ << "\n";
    prompt();
}

void ConsoleView::showProblem(const ProblemScreen& screen) {
    enter(ScreenId::Problem);
    can_retry_ = screen.can_retry;
    out_ << "\n";
    text(kProblem, screen.message);
    out_ << "\n";
    prompt();
}

bool ConsoleView::handleLine(const std::string& line, IUserActions& actions) {
    const std::string input = command(line);
    // An action redraws the view, so nothing here may be used after calling one
    switch (screen_) {
        case ScreenId::Home: {
            if (input == "q") return false;
            const std::size_t themes = home_.themes.size();
            const std::size_t unfinished = home_.unfinished.size();
            const std::size_t total = themes + unfinished + home_.finished.size();
            for (std::size_t i = 0; i < total; ++i) {
                if (input != std::to_string(i + 1)) continue;
                if (i < themes) {
                    const std::string id = home_.themes[i].id;
                    actions.startStory(id);
                } else if (i < themes + unfinished) {
                    actions.openStory(home_.unfinished[i - themes].id);
                } else {
                    actions.openStory(home_.finished[i - themes - unfinished].id);
                }
                return true;
            }
            break;
        }
        case ScreenId::Page:
            if (input.empty()) { actions.next(); return true; }
            if (input == "p" && can_go_back_) { actions.back(); return true; }
            if (input == "h") { actions.goHome(); return true; }
            break;
        case ScreenId::Choices:
            if (input == "p") { actions.back(); return true; }
            if (input == "h") { actions.goHome(); return true; }
            for (const auto& id : choice_ids_) {
                if (input == command(id)) {
                    const std::string chosen = id;
                    actions.choose(chosen);
                    return true;
                }
            }
            break;
        case ScreenId::End:
            if (input.empty() || input == "h") { actions.goHome(); return true; }
            break;
        case ScreenId::Problem:
            if (input == "r" && can_retry_) { actions.retry(); return true; }
            if (input == "h") { actions.goHome(); return true; }
            break;
        case ScreenId::Busy:
            return true;
    }
    prompt();  // Not understood
    return true;
}

}  // namespace littletales
