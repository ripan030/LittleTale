#pragma once

#include <QColor>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include "library_model.h"
#include "ui/story_view.h"

namespace littletales {

// Makes the bundled font the default. Call once, before loading any QML.
bool useAppFont();

// The bridge between the presenter and QML. The presenter calls the show
// methods, QML reads the properties and calls the invokable actions.
class QtStoryView : public QObject, public IStoryView {
    Q_OBJECT
    // "profiles", "home", "busy", "page", "choices", "end" or "problem"
    Q_PROPERTY(QString screen READ screen NOTIFY changed)
    Q_PROPERTY(QString childName READ childName NOTIFY changed)
    Q_PROPERTY(qlonglong childId READ childId NOTIFY changed)  // The current child
    // {id, name, age, language, pronoun, favourites}, oldest first
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY changed)
    Q_PROPERTY(QVariantList themes READ themes NOTIFY changed)          // {id, name}
    // The parent's: {id, name, setting, mood, picture}
    Q_PROPERTY(QVariantList ownThemes READ ownThemes NOTIFY changed)
    // Theme ID to picture, for the parent's themes, deleted ones included
    Q_PROPERTY(QVariantMap themePictures READ themePictures NOTIFY changed)
    // {id, title, theme, date, favourite, progress}, favourites first. `progress`
    // is empty for a story that is not partway through.
    Q_PROPERTY(QAbstractItemModel* library READ libraryModel CONSTANT)
    Q_PROPERTY(bool hasStories READ hasStories NOTIFY changed)
    // {themeId, text}; empty if nothing is suggested
    Q_PROPERTY(QVariantMap suggestion READ suggestion NOTIFY changed)
    // The story in progress last used, as in `library`; empty if none
    Q_PROPERTY(QVariantMap continueStory READ continueStory NOTIFY changed)
    Q_PROPERTY(QString busyMessage READ busyMessage NOTIFY changed)
    Q_PROPERTY(bool canCancel READ canCancel NOTIFY changed)
    Q_PROPERTY(QString storyTitle READ storyTitle NOTIFY changed)
    // On the end screen: the story, and "loved", "ok", "no" or empty
    Q_PROPERTY(qlonglong storyId READ storyId NOTIFY changed)
    Q_PROPERTY(QString rating READ rating NOTIFY changed)
    Q_PROPERTY(QString chapterTitle READ chapterTitle NOTIFY changed)
    Q_PROPERTY(int chapterNumber READ chapterNumber NOTIFY changed)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY changed)
    Q_PROPERTY(QStringList paragraphs READ paragraphs NOTIFY changed)
    Q_PROPERTY(QString question READ question NOTIFY changed)
    Q_PROPERTY(QVariantList choices READ choices NOTIFY changed)        // {id, label, picture}
    Q_PROPERTY(QString problemMessage READ problemMessage NOTIFY changed)
    Q_PROPERTY(bool canRetry READ canRetry NOTIFY changed)
    Q_PROPERTY(QString themeId READ themeId NOTIFY changed)
    Q_PROPERTY(int chapterCount READ chapterCount NOTIFY changed)
    // Reading preferences. Separate signal: changing one must not turn the page.
    Q_PROPERTY(bool night READ night WRITE setNight NOTIFY preferencesChanged)
    Q_PROPERTY(int storySize READ storySize WRITE setStorySize NOTIFY preferencesChanged)

public:
    // The presenter needs the view first, so this is set afterwards.
    void setActions(IUserActions* actions) { actions_ = actions; }

    void showProfiles(const ProfilesScreen& screen) override;
    void showHome(const HomeScreen& screen) override;
    void showBusy(const std::string& message, bool can_cancel = false) override;
    void showPage(const PageScreen& screen) override;
    void showChoices(const ChoiceScreen& screen) override;
    void showEnd(const EndScreen& screen) override;
    void showProblem(const ProblemScreen& screen) override;

    static constexpr int kMinStorySize = 20;
    static constexpr int kMaxStorySize = 34;

    // Rich text for a paragraph with its spoken lines in `colour`. The
    // paragraph is escaped first, so nothing in it is read as markup.
    Q_INVOKABLE QString markSpeech(const QString& paragraph, const QColor& colour) const;

    Q_INVOKABLE void startStory(const QString& themeId);
    Q_INVOKABLE void openStory(qlonglong storyId);
    Q_INVOKABLE void setFavourite(qlonglong storyId, bool favourite);
    Q_INVOKABLE void deleteStory(qlonglong storyId);
    // "loved", "ok" or "no"
    Q_INVOKABLE void rateStory(qlonglong storyId, const QString& rating);
    Q_INVOKABLE void next();
    Q_INVOKABLE void back();
    Q_INVOKABLE void choose(const QString& choiceId);
    Q_INVOKABLE void retry();
    Q_INVOKABLE void acceptSuggestion();
    Q_INVOKABLE void dismissSuggestion();
    Q_INVOKABLE void goHome();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void showProfiles();
    Q_INVOKABLE void selectProfile(qlonglong childId);
    // Takes a map like those in `profiles`, with ID 0 for a new one. Returns
    // {id, error}; `error` is empty if it was saved.
    Q_INVOKABLE QVariantMap saveProfile(const QVariantMap& profile, bool select);
    Q_INVOKABLE void deleteProfile(qlonglong childId);
    Q_INVOKABLE void deleteAllData();
    // As saveProfile, with a map like those in `ownThemes`
    Q_INVOKABLE QVariantMap saveTheme(const QVariantMap& theme);
    Q_INVOKABLE void deleteTheme(qlonglong themeId);

    // {lines, input, output, cost, partly, atLeast, date}. A line is {stage,
    // role, model, input, output, cost}, all but the stage ready to show.
    Q_INVOKABLE QVariantMap storyUsage(qlonglong storyId) const;
    Q_INVOKABLE QVariantMap totalUsage() const;

    QString screen() const;
    QString childName() const { return childName_; }
    qlonglong childId() const { return childId_; }
    QVariantList profiles() const { return profiles_; }
    QVariantList themes() const { return themes_; }
    QVariantList ownThemes() const { return ownThemes_; }
    QVariantMap themePictures() const { return themePictures_; }
    QVariantList library() const { return library_.stories(); }
    QAbstractItemModel* libraryModel() { return &library_; }
    bool hasStories() const { return !library_.stories().isEmpty(); }
    QVariantMap continueStory() const { return continueStory_; }
    QVariantMap suggestion() const { return suggestion_; }
    QString busyMessage() const { return busyMessage_; }
    bool canCancel() const { return canCancel_; }
    QString storyTitle() const { return storyTitle_; }
    qlonglong storyId() const { return storyId_; }
    QString rating() const { return rating_; }
    QString chapterTitle() const { return chapterTitle_; }
    int chapterNumber() const { return chapterNumber_; }
    bool canGoBack() const { return canGoBack_; }
    QStringList paragraphs() const { return paragraphs_; }
    QString question() const { return question_; }
    QVariantList choices() const { return choices_; }
    QString problemMessage() const { return problemMessage_; }
    bool canRetry() const { return canRetry_; }
    QString themeId() const { return themeId_; }
    int chapterCount() const { return chapterCount_; }
    bool night() const { return night_; }
    void setNight(bool night);
    int storySize() const { return storySize_; }
    void setStorySize(int size);  // Kept within the limits above

signals:
    void changed();  // QML re-reads the properties it uses
    void preferencesChanged();

private:
    void show(ScreenId screen);

    IUserActions* actions_ = nullptr;
    ScreenId screen_ = ScreenId::Busy;
    QString childName_;
    qlonglong childId_ = 0;
    QVariantList profiles_;
    QVariantList themes_;
    QVariantList ownThemes_;
    QVariantMap themePictures_;
    LibraryModel library_{this};
    QVariantMap continueStory_;
    QVariantMap suggestion_;
    QString busyMessage_;
    bool canCancel_ = false;
    QString storyTitle_;
    qlonglong storyId_ = 0;
    QString rating_;
    QString chapterTitle_;
    int chapterNumber_ = 0;
    bool canGoBack_ = false;
    QStringList paragraphs_;
    QString question_;
    QVariantList choices_;
    QString problemMessage_;
    bool canRetry_ = false;
    QString themeId_;
    int chapterCount_ = 0;
    bool night_ = true;
    int storySize_ = 28;
};

}  // namespace littletales
