#include <cstdlib>
#include <exception>
#include <iostream>
#include <memory>
#include <string>

#include <termios.h>
#include <unistd.h>

#include "app/app_context.h"
#include "console/console_view.h"
#include "ui/story_presenter.h"

using namespace littletales;

// Diagnostics go to stderr; stdout is only what the user is meant to see.
int main(int argc, char* argv[]) {
    const bool use_dummy = (argc > 1 && std::string(argv[1]) == "--dummy");
    const auto log = [](const std::string& line) { std::cerr << line << "\n"; };

    std::unique_ptr<AppContext> app;
    try {
        app = std::make_unique<AppContext>(optionsFromEnvironment(use_dummy), log);
    } catch (const std::exception& e) {
        log(e.what());
        return 1;
    }

    // https://no-color.org
    const char* no_color = std::getenv("NO_COLOR");
    const bool colour = isatty(STDOUT_FILENO) && !(no_color && *no_color);

    ConsoleView view(std::cout, colour, [] {
        if (isatty(STDIN_FILENO)) {
            tcflush(STDIN_FILENO, TCIFLUSH);
        }
    });
    InlineRunner runner;
    StoryPresenter presenter(app->manager(), app->repository(), app->config(), app->child(),
                             view, runner, log);

    presenter.start();
    for (std::string line; std::getline(std::cin, line);) {
        if (!view.handleLine(line, presenter)) {
            break;
        }
    }
    return 0;
}
