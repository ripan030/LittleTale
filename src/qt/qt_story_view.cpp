#include "qt_story_view.h"

#include <QDateTime>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QLocale>
#include <QRegularExpression>
#include <QVariantMap>

#include <algorithm>
#include <tuple>
#include <utility>
#include <vector>

namespace littletales {

namespace {

QString text(const std::string& value) {
    return QString::fromStdString(value);
}

// Still to be read to the end: no ending yet, or left partway through
bool inProgress(const StoryCard& story, bool unfinished) {
    return unfinished || story.last_page > 0;
}

// When the story was last read, or changed if that is later
const std::string& lastUsed(const StoryCard& story) {
    return std::max(story.updated_at, story.last_read_at);
}

QVariantMap storyMap(const StoryCard& story, bool unfinished, int chapterCount) {
    const QDateTime when = QDateTime::fromString(text(story.updated_at), Qt::ISODate);
    return {{"id", static_cast<qlonglong>(story.id)},
            {"title", text(story.title)},
            {"theme", text(story.theme_id)},
            {"date", QLocale(QLocale::English).toString(when.toLocalTime().date(), "d MMM")},
            {"favourite", story.favourite},
            {"finished", !unfinished},
            {"rating", text(story.rating)},
            {"progress", !inProgress(story, unfinished) ? QString()
                         : !story.written ? QStringLiteral("Not written yet")
                         : QStringLiteral("Chapter %1 of %2")
                               .arg(story.last_page + 1)
                               .arg(chapterCount)}};
}

// The file name of a choice's picture. Anything not in the set gets the star,
// which also keeps a saved ID from naming another file.
QString pictureName(const std::string& id) {
    const QString name = text(id);
    static const QRegularExpression word("^[a-z_]+$");
    return word.match(name).hasMatch() &&
                   QFile::exists(":/LittleTales/pictures/" + name + ".svg")
               ? name
               : "star";
}

QVariantList profileMaps(const std::vector<ProfileCard>& profiles) {
    QVariantList maps;
    for (const auto& profile : profiles) {
        QStringList favourites;
        for (const auto& favourite : profile.favourites) favourites.append(text(favourite));
        maps.append(QVariantMap{{"id", static_cast<qlonglong>(profile.id)},
                                {"name", text(profile.name)},
                                {"age", profile.age},
                                {"language", text(profile.language)},
                                {"pronoun", text(profile.pronoun)},
                                {"favourites", favourites}});
    }
    return maps;
}

QString tokenCount(std::int64_t tokens) {
    return QLocale(QLocale::English).toString(static_cast<qlonglong>(tokens));
}

QString dollars(const std::optional<double>& cost) {
    if (!cost) return "no price";
    if (*cost > 0 && *cost < 0.0001) return "under $0.0001";
    return "$" + QString::number(*cost, 'f', 4);
}

QVariantMap usageMap(const UsageReport& report) {
    QVariantList lines;
    for (const auto& line : report.lines) {
        QString model = text(line.model);
        if (model.startsWith("gemini-")) model.remove(0, 7);  // Every one has it
        lines.append(QVariantMap{{"stage", line.stage},
                                 {"role", line.checking ? "Checking" : "Writing"},
                                 {"model", model},
                                 {"input", tokenCount(line.input_tokens)},
                                 {"output", tokenCount(line.output_tokens)},
                                 {"cost", dollars(line.cost)}});
    }
    const bool at_least = report.unpriced && report.cost;
    return {{"lines", lines},
            {"input", tokenCount(report.input_tokens)},
            {"output", tokenCount(report.output_tokens)},
            {"cost", dollars(report.cost)},
            {"atLeast", at_least},
            {"partly", report.partly},
            {"date", text(report.prices_date)}};
}

}  // namespace

bool useAppFont() {
    const int id = QFontDatabase::addApplicationFont(":/LittleTales/fonts/Baloo2.ttf");
    const QStringList families = QFontDatabase::applicationFontFamilies(id);
    if (families.isEmpty()) return false;  // The system font still works
    QGuiApplication::setFont(QFont(families.first()));
    return true;
}

void QtStoryView::showProfiles(const ProfilesScreen& screen) {
    profiles_ = profileMaps(screen.profiles);
    show(ScreenId::Profiles);
}

void QtStoryView::showHome(const HomeScreen& screen) {
    childName_ = text(screen.child_name);
    childId_ = screen.child_id;
    profiles_ = profileMaps(screen.profiles);
    themes_.clear();
    for (const auto& theme : screen.themes) {
        themes_.append(QVariantMap{{"id", text(theme.id)}, {"name", text(theme.name)}});
    }
    ownThemes_.clear();
    themePictures_.clear();
    for (const auto& theme : screen.own_themes) {
        const QString key = text(customThemeId(theme.id));
        themePictures_.insert(key, text(theme.picture));
        if (theme.deleted) continue;
        ownThemes_.append(QVariantMap{{"id", static_cast<qlonglong>(theme.id)},
                                      {"name", text(theme.name)},
                                      {"setting", text(theme.setting)},
                                      {"mood", text(theme.mood)},
                                      {"picture", text(theme.picture)}});
    }
    // Favourites first, then the latest. ISO times sort as text.
    std::vector<std::pair<StoryCard, bool>> stories;
    for (const auto& story : screen.unfinished) stories.emplace_back(story, true);
    for (const auto& story : screen.finished) stories.emplace_back(story, false);
    std::sort(stories.begin(), stories.end(), [](const auto& a, const auto& b) {
        const StoryCard& x = a.first;
        const StoryCard& y = b.first;
        return std::tie(x.favourite, x.updated_at, x.id) >
               std::tie(y.favourite, y.updated_at, y.id);
    });
    QVariantList library;
    for (const auto& [story, unfinished] : stories) {
        library.append(storyMap(story, unfinished, screen.chapter_count));
    }
    library_.update(library);

    const std::pair<StoryCard, bool>* latest = nullptr;
    for (const auto& entry : stories) {
        const auto& [story, unfinished] = entry;
        if (inProgress(story, unfinished) &&
            (!latest || std::tie(lastUsed(story), story.id) >
                            std::tie(lastUsed(latest->first), latest->first.id))) {
            latest = &entry;
        }
    }
    continueStory_ = latest ? storyMap(latest->first, latest->second, screen.chapter_count)
                            : QVariantMap{};
    suggestion_ = screen.suggestion
                      ? QVariantMap{{"themeId", text(screen.suggestion->theme_id)},
                                    {"text", text(screen.suggestion->text)}}
                      : QVariantMap{};
    show(ScreenId::Home);
}

void QtStoryView::showBusy(const std::string& message, bool can_cancel) {
    busyMessage_ = text(message);
    canCancel_ = can_cancel;
    show(ScreenId::Busy);
}

void QtStoryView::showPage(const PageScreen& screen) {
    storyTitle_ = text(screen.story_title);
    chapterTitle_ = text(screen.chapter_title);
    chapterNumber_ = screen.number;
    canGoBack_ = screen.can_go_back;
    themeId_ = text(screen.theme_id);
    chapterCount_ = screen.chapter_count;
    paragraphs_.clear();
    for (const auto& paragraph : screen.paragraphs) {
        paragraphs_.append(text(paragraph));
    }
    show(ScreenId::Page);
}

void QtStoryView::showChoices(const ChoiceScreen& screen) {
    question_ = text(screen.question);
    choices_.clear();
    for (const auto& choice : screen.choices) {
        choices_.append(QVariantMap{{"id", text(choice.id)}, {"label", text(choice.label)},
                                    {"picture", pictureName(choice.picture)}});
    }
    show(ScreenId::Choices);
}

void QtStoryView::showEnd(const EndScreen& screen) {
    storyTitle_ = text(screen.story_title);
    storyId_ = screen.story_id;
    rating_ = text(screen.rating);
    show(ScreenId::End);
}

void QtStoryView::showProblem(const ProblemScreen& screen) {
    problemMessage_ = text(screen.message);
    canRetry_ = screen.can_retry;
    show(ScreenId::Problem);
}

QString QtStoryView::markSpeech(const QString& paragraph, const QColor& colour) const {
    // Escaping turns a straight double quote into &quot;. Models also use single
    // quotes, whatever the prompt says. One of those opens speech only at the
    // start of a word, and closes it only beside punctuation, so that the
    // apostrophes in "Pip's" and "the birds' nest" do neither.
    static const QRegularExpression spoken(
        QStringLiteral("(&quot;.*?&quot;|\u201C.*?\u201D|"
                       "(?<![^\\s(\u2013\u2014-])['\u2018](?=\\S)"
                       "(?:(?!\\s['\u2018]\\w).)*?"
                       "(?:(?<=[.,!?\u2026\u0964\u2014-])['\u2019]|['\u2019](?=[.,!?]))(?!\\w))"),
        QRegularExpression::UseUnicodePropertiesOption);
    QString result = paragraph.toHtmlEscaped();
    result.replace(spoken,
                   "<b><font color=\"" + colour.name() + "\">\\1</font></b>");
    return result;
}

void QtStoryView::setNight(bool night) {
    if (night == night_) return;
    night_ = night;
    emit preferencesChanged();
}

void QtStoryView::setStorySize(int size) {
    size = std::clamp(size, kMinStorySize, kMaxStorySize);
    if (size == storySize_) return;
    storySize_ = size;
    emit preferencesChanged();
}

void QtStoryView::startStory(const QString& themeId) {
    if (actions_) actions_->startStory(themeId.toStdString());
}

void QtStoryView::openStory(qlonglong storyId) {
    if (actions_) actions_->openStory(storyId);
}

void QtStoryView::setFavourite(qlonglong storyId, bool favourite) {
    if (actions_) actions_->setFavourite(storyId, favourite);
}

void QtStoryView::deleteStory(qlonglong storyId) {
    if (actions_) actions_->deleteStory(storyId);
}

void QtStoryView::rateStory(qlonglong storyId, const QString& rating) {
    if (!actions_) return;
    if (rating == "loved") actions_->rateStory(storyId, Rating::Loved);
    else if (rating == "ok") actions_->rateStory(storyId, Rating::Ok);
    else if (rating == "no") actions_->rateStory(storyId, Rating::No);
}

void QtStoryView::next() {
    if (actions_) actions_->next();
}

void QtStoryView::back() {
    if (actions_) actions_->back();
}

void QtStoryView::choose(const QString& choiceId) {
    if (actions_) actions_->choose(choiceId.toStdString());
}

void QtStoryView::acceptSuggestion() {
    if (actions_) actions_->acceptSuggestion();
}

void QtStoryView::dismissSuggestion() {
    if (actions_) actions_->dismissSuggestion();
}

void QtStoryView::retry() {
    if (actions_) actions_->retry();
}

void QtStoryView::goHome() {
    if (actions_) actions_->goHome();
}

void QtStoryView::cancel() {
    if (actions_) actions_->cancel();
}

void QtStoryView::showProfiles() {
    if (actions_) actions_->showProfiles();
}

void QtStoryView::selectProfile(qlonglong childId) {
    if (actions_) actions_->selectProfile(childId);
}

QVariantMap QtStoryView::saveProfile(const QVariantMap& map, bool select) {
    ChildProfile profile;
    profile.id = map.value("id").toLongLong();
    profile.name = map.value("name").toString().toStdString();
    profile.age = map.value("age").toInt();
    profile.language = map.value("language").toString().toStdString();
    profile.pronoun = map.value("pronoun").toString().toStdString();
    for (const auto& favourite : map.value("favourites").toStringList()) {
        profile.favourites.push_back(favourite.toStdString());
    }
    const ProfileSaved saved =
        actions_ ? actions_->saveProfile(profile, select) : ProfileSaved{};
    return {{"id", static_cast<qlonglong>(saved.id)}, {"error", text(saved.error)}};
}

void QtStoryView::deleteProfile(qlonglong childId) {
    if (actions_) actions_->deleteProfile(childId);
}

void QtStoryView::deleteAllData() {
    if (actions_) actions_->deleteAllData();
}

QVariantMap QtStoryView::saveTheme(const QVariantMap& map) {
    CustomTheme theme;
    theme.id = map.value("id").toLongLong();
    theme.name = map.value("name").toString().toStdString();
    theme.setting = map.value("setting").toString().toStdString();
    theme.mood = map.value("mood").toString().toStdString();
    theme.picture = map.value("picture").toString().toStdString();
    const ThemeSaved saved = actions_ ? actions_->saveTheme(theme) : ThemeSaved{};
    return {{"id", static_cast<qlonglong>(saved.id)}, {"error", text(saved.error)}};
}

void QtStoryView::deleteTheme(qlonglong themeId) {
    if (actions_) actions_->deleteTheme(themeId);
}

QVariantMap QtStoryView::storyUsage(qlonglong storyId) const {
    return usageMap(actions_ ? actions_->storyUsage(storyId) : UsageReport{});
}

QVariantMap QtStoryView::totalUsage() const {
    return usageMap(actions_ ? actions_->totalUsage() : UsageReport{});
}

QString QtStoryView::screen() const {
    switch (screen_) {
        case ScreenId::Profiles: return "profiles";
        case ScreenId::Home:    return "home";
        case ScreenId::Busy:    return "busy";
        case ScreenId::Page:    return "page";
        case ScreenId::Choices: return "choices";
        case ScreenId::End:     return "end";
        case ScreenId::Problem: return "problem";
    }
    return {};
}

void QtStoryView::show(ScreenId screen) {
    screen_ = screen;
    emit changed();
}

}  // namespace littletales
