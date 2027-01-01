#include "ui/story_presenter.h"

#include <exception>
#include <regex>
#include <utility>
#include <vector>

#include "pricing/price_table.h"
#include "profile/profile_validator.h"
#include "recommend/wording.h"
#include "story/recommendation_input.h"
#include "theme/theme_catalog.h"

namespace littletales {

namespace {

const char* friendlyMessage(StoryError error) {
    switch (error) {
        case StoryError::GenerationFailed: return "Oh no! The story did not come.";
        case StoryError::Blocked:          return "Let us pick a different story.";
        case StoryError::Offline:
            return "You seem to be offline. Saved stories still work.";
        case StoryError::TooSlow:          return "This is taking too long.";
        case StoryError::RateLimited:
            return "Too many stories for now. Try again later.";
        case StoryError::KeyRejected:      return "The API key was not accepted.";
        default:                           return "Something went wrong.";
    }
}

// Trying the same again could work
bool worthRetrying(StoryError error) {
    return error == StoryError::GenerationFailed || error == StoryError::Offline ||
           error == StoryError::TooSlow || error == StoryError::RateLimited;
}

// The page already says "Chapter N:", and the writer sometimes puts it in the title too
std::string bareTitle(const std::string& title) {
    static const std::regex number("^\\s*chapter\\s*[0-9]+\\s*(?::|\\.|-|\u2013|\u2014)\\s*(?=\\S)",
                                   std::regex::icase);
    return std::regex_replace(title, number, "");
}

UsageReport usageReport(const std::vector<UsageSum>& sums) {
    UsageReport report;
    report.prices_date = pricing::kPricesDate;
    for (const auto& sum : sums) {
        UsageLine line;
        line.stage = sum.stage;
        line.checking = sum.role == UsageRole::Judge;
        line.model = sum.tokens.model;
        line.input_tokens = sum.tokens.input_tokens;
        line.output_tokens = sum.tokens.output_tokens + sum.tokens.thought_tokens;
        line.cost = pricing::estimateCost(sum.tokens);
        report.input_tokens += line.input_tokens;
        report.output_tokens += line.output_tokens;
        if (line.cost) report.cost = report.cost.value_or(0) + *line.cost;
        else report.unpriced = true;
        report.lines.push_back(std::move(line));
    }
    return report;
}

}  // namespace

StoryPresenter::StoryPresenter(StoryManager& manager,
                               IStoryRepository& repository,
                               const StoryConfig& config,
                               ChildProfile child,
                               IStoryView& view,
                               ITaskRunner& runner,
                               Log log,
                               std::chrono::milliseconds time_limit,
                               PresenterOptions options)
    : manager_(manager), repository_(repository), config_(config),
      child_(std::move(child)), view_(view), runner_(runner), log_(std::move(log)),
      time_limit_(time_limit),
      profile_deleted_(options.profileDeleted),
      data_deleted_(options.dataDeleted), story_deleted_(options.storyDeleted),
      random_(options.seed) {
    if (options.recommender) recommender_.emplace(std::move(*options.recommender));
}

void StoryPresenter::start() {
    if (child_.id == 0) showProfilesScreen();
    else showHomeScreen();
}

void StoryPresenter::showProfiles() {
    if (screen_ == ScreenId::Busy) return;
    showProfilesScreen();
}

void StoryPresenter::selectProfile(int64_t child_id) {
    if (!managing()) return;
    const auto found = repository_.getChildProfile(child_id);
    if (!found.ok || !found.value) {
        log(found.ok ? "Profile not found." : found.message);
        refresh();
        return;
    }
    child_ = *found.value;
    showHomeScreen();
}

ProfileSaved StoryPresenter::saveProfile(const ChildProfile& profile, bool select) {
    if (!managing()) return {0, "Please wait."};
    const auto valid = validateProfile(profile);
    if (!valid.ok) return {0, valid.message};
    const auto saved = repository_.saveChildProfile(valid.value);
    if (!saved.ok) {
        log(saved.message);
        return {0, "The profile could not be saved."};
    }
    if (select || saved.value == child_.id) {
        child_ = valid.value;
        child_.id = saved.value;
    }
    if (select) showHomeScreen();
    else refresh();
    return {saved.value, ""};
}

void StoryPresenter::deleteProfile(int64_t child_id) {
    if (!managing()) return;
    const auto removed = repository_.deleteChildProfile(child_id);
    if (!removed.ok) {
        log(removed.message);
    } else if (profile_deleted_) {
        profile_deleted_(child_id);
    }
    if (removed.ok && child_id == child_.id) {
        offered_.erase(child_id);
        turned_down_.erase(child_id);
        child_ = {};
        showProfilesScreen();
        return;
    }
    refresh();
}

void StoryPresenter::deleteAllData() {
    if (!managing()) return;
    const auto removed = repository_.deleteAllData();
    if (!removed.ok) {
        log(removed.message);
        refresh();
        return;
    }
    if (data_deleted_) data_deleted_();
    offered_.clear();
    turned_down_.clear();
    child_ = {};
    showProfilesScreen();
}

ThemeSaved StoryPresenter::saveTheme(const CustomTheme& theme) {
    if (screen_ != ScreenId::Home) return {0, "Please wait."};
    const auto valid = validateTheme(theme);
    if (!valid.ok) return {0, valid.message};
    const auto saved = repository_.saveTheme(valid.value);
    if (!saved.ok) {
        log(saved.message);
        return {0, "The theme could not be saved."};
    }
    showHomeScreen();
    return {saved.value, ""};
}

void StoryPresenter::deleteTheme(int64_t theme_id) {
    if (screen_ != ScreenId::Home) return;
    const auto removed = repository_.deleteTheme(theme_id);
    if (!removed.ok) log(removed.message);
    showHomeScreen();
}

void StoryPresenter::startStory(const std::string& theme_id) {
    if (screen_ != ScreenId::Home || !findTheme(config_, repository_, theme_id, false)) return;
    generate("Writing your story...", [this, theme_id](const RequestControl& control) {
        return manager_.startStory(child_.id, theme_id, control);
    }, true);
}

void StoryPresenter::openStory(int64_t story_id) {
    if (screen_ != ScreenId::Home) return;
    story_id_ = story_id;
    generate("Opening your story...", [this, story_id](const RequestControl& control) {
        return manager_.resumeStory(story_id, control);
    });
}

void StoryPresenter::setFavourite(int64_t story_id, bool favourite) {
    if (screen_ != ScreenId::Home) return;
    const auto saved = repository_.setFavourite(story_id, favourite);
    if (!saved.ok) log(saved.message);
    showHomeScreen();
}

void StoryPresenter::deleteStory(int64_t story_id) {
    if (screen_ != ScreenId::Home) return;
    const auto removed = repository_.deleteStory(story_id);
    if (!removed.ok) log(removed.message);
    else if (story_deleted_) story_deleted_(story_id);
    showHomeScreen();
}

void StoryPresenter::rateStory(int64_t story_id, Rating rating) {
    const bool at_end = screen_ == ScreenId::End && story_id == story_id_;
    if (!at_end && screen_ != ScreenId::Home) return;
    const auto story = repository_.getStoryById(story_id);
    if (!story.ok || !story.value || story.value->child_id != child_.id ||
        story.value->status != StoryStatus::COMPLETED) {
        return;
    }
    const char* value = rating == Rating::Loved ? "loved" : rating == Rating::Ok ? "ok" : "no";
    const auto saved = repository_.setRating(story_id, value);
    if (!saved.ok) log(saved.message);
    if (at_end) showEndScreen();
    else showHomeScreen();
}

void StoryPresenter::showEndScreen() {
    screen_ = ScreenId::End;
    const auto features = repository_.getFeatures(story_id_);
    if (!features.ok) log(features.message);
    view_.showEnd({story_.title, story_id_,
                   features.ok && features.value ? features.value->rating : ""});
}

std::optional<SuggestionCard> StoryPresenter::suggestionCard(const HomeScreen& screen) {
    if (!recommender_ || screen.finished.empty()) return std::nullopt;
    const auto themeName = [&screen](const std::string& id) -> std::string {
        for (const auto& theme : screen.themes) {
            if (theme.id == id) return theme.name;
        }
        return "";
    };

    auto found = offered_.find(child_.id);
    // Its theme may have been deleted since
    if (found != offered_.end() && themeName(found->second.idea.theme).empty()) {
        offered_.erase(found);
        found = offered_.end();
    }
    if (found == offered_.end()) {
        const auto stories = repository_.listFeatures(child_.id);
        if (!stories.ok) {
            log(stories.message);
            return std::nullopt;
        }
        std::vector<std::string> themes;
        for (const auto& theme : screen.themes) themes.push_back(theme.id);
        const auto picked =
            recommender_->recommend(themes, examplesOf(stories.value), historyOf(stories.value),
                                    turned_down_[child_.id], random_);
        if (!picked) return std::nullopt;
        found = offered_.emplace(child_.id, *picked).first;
    }
    const recommender::Idea& idea = found->second.idea;
    return SuggestionCard{idea.theme, recommender::cardText(idea, themeName(idea.theme))};
}

void StoryPresenter::acceptSuggestion() {
    const auto found = offered_.find(child_.id);
    if (screen_ != ScreenId::Home || found == offered_.end()) return;
    const StoryRequest request{found->second.idea.theme, found->second.idea,
                               found->second.explored};
    if (!findTheme(config_, repository_, request.theme_id, false)) return;
    offered_.erase(found);
    generate("Writing your story...", [this, request](const RequestControl& control) {
        return manager_.startStory(child_.id, request, control);
    }, true);
}

void StoryPresenter::dismissSuggestion() {
    const auto found = offered_.find(child_.id);
    if (screen_ != ScreenId::Home || found == offered_.end()) return;
    turned_down_[child_.id].push_back(found->second.idea);
    offered_.erase(found);
    showHomeScreen();  // Picks another
}

UsageReport StoryPresenter::storyUsage(int64_t story_id) {
    const auto sums = repository_.getStoryUsage(story_id);
    const auto story = repository_.getStoryById(story_id);
    if (!sums.ok) log(sums.message);
    UsageReport report = usageReport(sums.value);
    if (!story.ok || !story.value || report.lines.empty()) return report;
    // Each stage that has chapters was written at some cost
    for (int stage = 1; stage <= 2; ++stage) {
        bool recorded = false;
        for (const auto& line : report.lines) {
            recorded = recorded || (line.stage == stage && !line.checking);
        }
        const bool written = static_cast<int>(story.value->chapters.size()) >=
                             stage * kChaptersPerStage;
        report.partly = report.partly || (written && !recorded);
    }
    return report;
}

UsageReport StoryPresenter::totalUsage() {
    const auto sums = repository_.getTotalUsage();
    if (!sums.ok) log(sums.message);
    return usageReport(sums.value);
}

void StoryPresenter::next() {
    if (screen_ != ScreenId::Page) return;
    if (page_ + 1 < story_.chapters.size()) {
        ++page_;
        showCurrentPage();
    } else if (story_.status == StoryStatus::WAITING_FOR_CHOICE && story_.interaction) {
        screen_ = ScreenId::Choices;
        ChoiceScreen screen;
        screen.question = story_.interaction->prompt;
        for (const auto& choice : story_.interaction->choices) {
            screen.choices.push_back({choice.choice_id, choice.label, choice.picture});
        }
        view_.showChoices(screen);
    } else {
        // Read to the end, so it opens from the start next time
        savePlace(0);
        const auto counted = repository_.addFinish(story_id_);
        if (!counted.ok) log(counted.message);
        showEndScreen();
    }
}

void StoryPresenter::back() {
    if (screen_ == ScreenId::Choices) {
        screen_ = ScreenId::Page;
        showCurrentPage();
    } else if (screen_ == ScreenId::Page && page_ > 0) {
        --page_;
        showCurrentPage();
    }
}

void StoryPresenter::choose(const std::string& choice_id) {
    if (screen_ != ScreenId::Choices) return;
    bool offered = false;
    for (const auto& choice : story_.interaction->choices) {
        offered = offered || choice.choice_id == choice_id;
    }
    if (!offered) return;

    generate("Writing the rest of your story...",
             [this, id = story_id_, choice_id](const RequestControl& control) {
                 return manager_.chooseBranch(id, choice_id, control);
             });
}

void StoryPresenter::retry() {
    if (screen_ != ScreenId::Problem || !can_retry_) return;
    generate("Trying again...", [this, id = story_id_](const RequestControl& control) {
        return manager_.resumeStory(id, control);
    });
}

void StoryPresenter::goHome() {
    if (screen_ == ScreenId::Home || screen_ == ScreenId::Busy || child_.id == 0) return;
    showHomeScreen();
}

void StoryPresenter::cancel() {
    if (screen_ != ScreenId::Busy || !control_ || control_->cancelled()) return;
    control_->cancel();
    // Stays busy until the worker has stopped
    view_.showBusy("Stopping...", false);
}

void StoryPresenter::generate(const std::string& message,
                              std::function<StoryResult(const RequestControl&)> call,
                              bool new_story) {
    screen_ = ScreenId::Busy;
    control_ = std::make_shared<RequestControl>(time_limit_);
    new_story_ = new_story;
    view_.showBusy(message, true);
    runner_.run([this, call = std::move(call), control = control_]() -> ITaskRunner::Done {
        StoryResult result;
        // An exception that leaves a worker thread ends the program
        try {
            result = call(*control);
        } catch (const std::exception& e) {
            result.error = StoryError::StorageError;
            result.message = e.what();
        }
        return [this, result] { onStory(result); };
    });
}

void StoryPresenter::onStory(const StoryResult& result) {
    const bool gave_up = control_ && control_->cancelled();
    control_.reset();
    if (gave_up) {
        // A story finished in spite of it is kept
        if (new_story_ && !result.ok() && result.story_id > 0) {
            // Never seen, so nothing is to be learnt from it
            const auto forgotten = repository_.forgetStory(result.story_id);
            if (!forgotten.ok) log(forgotten.message);
            const auto removed = repository_.deleteStory(result.story_id);
            if (!removed.ok) log(removed.message);
        }
        showHomeScreen();
        return;
    }

    if (result.story_id > 0) {
        story_id_ = result.story_id;
    }
    if (!result.ok() || result.story.chapters.empty()) {
        log(result.message);
        screen_ = ScreenId::Problem;
        can_retry_ = worthRetrying(result.error) && result.story_id > 0;
        view_.showProblem({friendlyMessage(result.error), can_retry_});
        return;
    }

    story_ = result.story;
    // The latest stage only; Stage 1 was logged when it was written
    if (!story_.continuation_model.empty()) {
        log("[Stage 2 answered by " + story_.continuation_model + "]");
    } else if (!story_.generation_model.empty()) {
        log("[Stage 1 answered by " + story_.generation_model + "]");
    }
    // Where reading stopped. The repository moves it to Chapter 3 when the rest
    // of a story is written.
    const auto saved = static_cast<std::size_t>(story_.last_page);
    page_ = saved < story_.chapters.size() ? saved : 0;
    screen_ = ScreenId::Page;
    showCurrentPage();
}

void StoryPresenter::showHomeScreen() {
    screen_ = ScreenId::Home;

    HomeScreen screen;
    screen.child_name = child_.name;
    screen.child_id = child_.id;
    for (const auto& theme : config_.getAllThemes()) {
        screen.themes.push_back({theme.id, theme.display_name});
    }

    const auto own = repository_.listThemes();
    if (!own.ok) log(own.message);
    else screen.own_themes = own.value;
    for (const auto& theme : screen.own_themes) {
        if (!theme.deleted) screen.themes.push_back({customThemeId(theme.id), theme.name});
    }

    screen.chapter_count = 2 * kChaptersPerStage;
    screen.profiles = profileCards();

    const auto cards = [this, &screen](const Result<std::vector<StorySummary>, RepoError>& found) {
        std::vector<StoryCard> result;
        if (!found.ok) {
            log(found.message);
            return result;
        }
        for (const auto& story : found.value) {
            const auto theme = findTheme(config_, screen.own_themes, story.theme, true);
            result.push_back({story.id, !story.title.empty() ? story.title
                                        : theme ? theme->display_name
                                                : story.theme,
                              story.theme, story.updated_at, story.favourite,
                              !story.title.empty(), story.last_page, story.last_read_at,
                              story.rating});
        }
        return result;
    };
    screen.finished = cards(repository_.getCompletedStoriesByChild(child_.id));
    screen.unfinished = cards(repository_.getRecoverableStories(child_.id));
    screen.suggestion = suggestionCard(screen);

    view_.showHome(screen);
}

void StoryPresenter::showProfilesScreen() {
    screen_ = ScreenId::Profiles;
    view_.showProfiles({profileCards()});
}

void StoryPresenter::refresh() {
    if (screen_ == ScreenId::Profiles) showProfilesScreen();
    else showHomeScreen();
}

bool StoryPresenter::managing() const {
    return screen_ == ScreenId::Home || screen_ == ScreenId::Profiles;
}

std::vector<ProfileCard> StoryPresenter::profileCards() const {
    std::vector<ProfileCard> cards;
    const auto found = repository_.listChildProfiles();
    if (!found.ok) {
        log(found.message);
        return cards;
    }
    for (const auto& profile : found.value) {
        cards.push_back({profile.id, profile.name, profile.age, profile.language,
                         profile.pronoun, profile.favourites});
    }
    return cards;
}

void StoryPresenter::savePlace(std::size_t page) {
    const auto saved = repository_.setLastPage(story_id_, static_cast<int>(page));
    if (!saved.ok) log(saved.message);
}

void StoryPresenter::showCurrentPage() {
    savePlace(page_);
    const Chapter& chapter = story_.chapters[page_];
    view_.showPage({story_.title, bareTitle(chapter.title), chapter.paragraphs,
                    chapter.chapter_number, page_ > 0, story_.theme_id,
                    2 * kChaptersPerStage});
}

void StoryPresenter::log(const std::string& line) const {
    if (log_) {
        log_(line);
    }
}

}  // namespace littletales
