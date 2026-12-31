#pragma once

#include <cstdint>
#include <string>

#include "profile/profile_types.h"
#include "ui/screens.h"

namespace littletales {

// Presenter -> user. A view must not call an action from inside a show method.
class IStoryView {
public:
    virtual ~IStoryView() = default;
    // Only a front end that starts without a child is shown this
    virtual void showProfiles(const ProfilesScreen&) {}
    virtual void showHome(const HomeScreen& screen) = 0;
    // `can_cancel`: cancel() would stop what is being waited for
    virtual void showBusy(const std::string& message, bool can_cancel) = 0;
    virtual void showPage(const PageScreen& screen) = 0;
    virtual void showChoices(const ChoiceScreen& screen) = 0;
    virtual void showEnd(const EndScreen& screen) = 0;
    virtual void showProblem(const ProblemScreen& screen) = 0;
};

// What the parent says the child thought of a story
enum class Rating { Loved, Ok, No };

// The ID of the saved profile, or why it was not saved
struct ProfileSaved {
    std::int64_t id = 0;
    std::string error;
};

// As ProfileSaved, for a theme
using ThemeSaved = ProfileSaved;

// User -> presenter. Every call returns without waiting for input.
class IUserActions {
public:
    virtual ~IUserActions() = default;
    virtual void startStory(const std::string& theme_id) = 0;
    virtual void openStory(int64_t story_id) = 0;
    virtual void setFavourite(int64_t story_id, bool favourite) = 0;
    virtual void deleteStory(int64_t story_id) = 0;  // The view asks first
    virtual void next() = 0;
    virtual void back() = 0;
    virtual void choose(const std::string& choice_id) = 0;
    virtual void retry() = 0;
    virtual void goHome() = 0;
    virtual void cancel() {}  // Stops the writing that is being waited for

    // Of a finished story, from its end or from Home
    virtual void rateStory(int64_t, Rating) {}

    // The idea offered on Home: write it, or ask for another
    virtual void acceptSuggestion() {}
    virtual void dismissSuggestion() {}

    // Tokens used and their estimated cost
    virtual UsageReport storyUsage(int64_t) { return {}; }
    virtual UsageReport totalUsage() { return {}; }

    // Profiles, for front ends that manage them
    virtual void showProfiles() {}
    virtual void selectProfile(int64_t) {}
    // A profile with ID 0 is new. `select` then opens that child's Home.
    virtual ProfileSaved saveProfile(const ChildProfile&, bool /*select*/) { return {}; }
    virtual void deleteProfile(int64_t) {}  // With their stories; the view asks first
    virtual void deleteAllData() {}         // The view asks first

    // A theme with ID 0 is new
    virtual ThemeSaved saveTheme(const CustomTheme&) { return {}; }
    virtual void deleteTheme(int64_t) {}    // The view asks first
};

}  // namespace littletales
