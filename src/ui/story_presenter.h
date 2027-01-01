#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "config/story_config.h"
#include "profile/profile_types.h"
#include "recommend/recommender.h"
#include "repository/story_repository.h"
#include "story/story_manager.h"
#include "ui/story_view.h"
#include "ui/task_runner.h"

namespace littletales {

// What a front end may turn on
struct PresenterOptions {
    // Without it, nothing is suggested
    std::optional<recommender::Config> recommender{};
    unsigned seed = std::random_device{}();  // For the random picks
    // Told of what was deleted, for whatever else is kept of a child
    std::function<void(std::int64_t)> profileDeleted{};
    std::function<void()> dataDeleted{};
    std::function<void(std::int64_t)> storyDeleted{};
};

// Runs the screen flow. Actions that the current screen does not offer are
// ignored. Only work given to the runner calls StoryManager, and no action is
// accepted while it runs, so there is one backend call at a time.
class StoryPresenter final : public IUserActions {
public:
    using Log = std::function<void(const std::string&)>;
    // For writing one half of a story, with every retry
    static constexpr std::chrono::milliseconds kTimeLimit{60000};

    // `child` must already be saved, or have ID 0 to ask who the story is for.
    // All references must outlive the presenter.
    StoryPresenter(StoryManager& manager,
                   IStoryRepository& repository,
                   const StoryConfig& config,
                   ChildProfile child,
                   IStoryView& view,
                   ITaskRunner& runner,
                   Log log = {},
                   std::chrono::milliseconds time_limit = kTimeLimit,
                   PresenterOptions options = {});

    void start();  // Shows Home, or Profiles without a child

    void startStory(const std::string& theme_id) override;
    void openStory(int64_t story_id) override;
    void setFavourite(int64_t story_id, bool favourite) override;
    void deleteStory(int64_t story_id) override;
    void rateStory(int64_t story_id, Rating rating) override;
    void acceptSuggestion() override;
    void dismissSuggestion() override;
    void next() override;
    void back() override;
    void choose(const std::string& choice_id) override;
    void retry() override;
    void goHome() override;
    void cancel() override;
    void showProfiles() override;
    void selectProfile(int64_t child_id) override;
    ProfileSaved saveProfile(const ChildProfile& profile, bool select) override;
    void deleteProfile(int64_t child_id) override;
    void deleteAllData() override;
    ThemeSaved saveTheme(const CustomTheme& theme) override;
    void deleteTheme(int64_t theme_id) override;
    UsageReport storyUsage(int64_t story_id) override;
    UsageReport totalUsage() override;

private:
    // `new_story`: the call creates one, which is deleted if the user gives up
    void generate(const std::string& message,
                  std::function<StoryResult(const RequestControl&)> call,
                  bool new_story = false);
    void onStory(const StoryResult& result);
    void showHomeScreen();
    void showProfilesScreen();
    void refresh();  // Home or Profiles, whichever is showing
    bool managing() const;
    std::vector<ProfileCard> profileCards() const;
    void showCurrentPage();
    void showEndScreen();
    // The current child's card, picking one if there is none. There is none
    // until a story has been finished: before that there is nothing to go on.
    std::optional<SuggestionCard> suggestionCard(const HomeScreen& screen);
    void savePlace(std::size_t page);
    void log(const std::string& line) const;

    StoryManager& manager_;
    IStoryRepository& repository_;
    const StoryConfig& config_;
    ChildProfile child_;
    IStoryView& view_;
    ITaskRunner& runner_;
    const Log log_;
    const std::chrono::milliseconds time_limit_;
    const std::function<void(std::int64_t)> profile_deleted_;
    const std::function<void()> data_deleted_;
    const std::function<void(std::int64_t)> story_deleted_;
    // For the work in progress; empty when there is none
    std::shared_ptr<RequestControl> control_;
    bool new_story_ = false;

    ScreenId screen_ = ScreenId::Home;
    Story story_;
    int64_t story_id_ = 0;
    std::size_t page_ = 0;
    bool can_retry_ = false;

    std::optional<recommender::Recommender> recommender_;
    std::mt19937 random_;
    // For each child: the idea on offer, kept until it is taken or turned down,
    // and those turned down since the app started
    std::map<int64_t, recommender::Pick> offered_;
    std::map<int64_t, std::vector<recommender::Idea>> turned_down_;
};

}  // namespace littletales
