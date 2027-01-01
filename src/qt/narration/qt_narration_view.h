#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "narration/audio_player.h"
#include "narration/service.h"

namespace littletales {

// A story's text, or nothing if it cannot be read
using StorySource = std::function<std::optional<narration::StoryText>(narration::StoryId)>;

// What QML reads and calls, as the singleton `Narration`
class QtNarrationView : public QObject {
    Q_OBJECT
    // Goes up when any story's audio changes
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    Q_PROPERTY(QVariantList tones READ tones CONSTANT)  // {id, label, description}
    // The story whose tone is being asked for, or 0
    Q_PROPERTY(qlonglong choosing READ choosing NOTIFY changed)
    Q_PROPERTY(bool askingDownload READ askingDownload NOTIFY changed)
    // The tone asked for last, to be shown first
    Q_PROPERTY(QString lastTone READ lastTone NOTIFY changed)

    // The story being listened to, or 0, and where it has got to
    Q_PROPERTY(qlonglong listening READ listening NOTIFY playbackChanged)
    Q_PROPERTY(QString title READ title NOTIFY playbackChanged)
    Q_PROPERTY(QString theme READ theme NOTIFY playbackChanged)
    Q_PROPERTY(int chapter READ chapter NOTIFY playbackChanged)  // From 1
    Q_PROPERTY(int chapterCount READ chapterCount NOTIFY playbackChanged)
    Q_PROPERTY(QString chapterTitle READ chapterTitle NOTIFY playbackChanged)
    Q_PROPERTY(QStringList paragraphs READ paragraphs NOTIFY playbackChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY playbackChanged)
    Q_PROPERTY(bool ended READ ended NOTIFY playbackChanged)    // After the last
    Q_PROPERTY(bool unplayable READ unplayable NOTIFY playbackChanged)
    // The sentence being spoken: which of `paragraphs`, or -1 for none, and
    // where in it, counted as QML counts characters
    Q_PROPERTY(int spokenParagraph READ spokenParagraph NOTIFY spokenChanged)
    Q_PROPERTY(int spokenStart READ spokenStart NOTIFY spokenChanged)
    Q_PROPERTY(int spokenEnd READ spokenEnd NOTIFY spokenChanged)

public:
    // All must outlive this
    QtNarrationView(narration::NarrationService& service, IAudioPlayer& player,
                    StorySource source);

    // {state, label, note, icon, enabled, tone}. `tone` is its label.
    // `state` is "none", "waiting",
    // "making", "ready", "failed", "getting" or "downloadFailed".
    Q_INVOKABLE QVariantMap info(qlonglong story) const;
    // The Play button. The title and theme are for the listening screen.
    Q_INVOKABLE void press(qlonglong story, const QString& title = {},
                           const QString& theme = {});
    Q_INVOKABLE void jump(int chapter);  // Plays it from its start
    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void playAgain();
    Q_INVOKABLE void leave();
    Q_INVOKABLE void choose(const QString& tone);  // Of the tone question
    // Asks for a story's audio where the tones are on the page already
    Q_INVOKABLE void ask(qlonglong story, const QString& tone);
    Q_INVOKABLE void cancel();    // Of the tone question
    Q_INVOKABLE void download();  // Yes to the download question
    Q_INVOKABLE void notNow();
    Q_INVOKABLE void hear(const QString& tone);

    int revision() const { return revision_; }
    QVariantList tones() const;
    QString lastTone() const { return QString::fromStdString(service_.lastTone()); }
    qlonglong choosing() const { return choosing_; }
    bool askingDownload() const { return pending_.has_value(); }
    qlonglong listening() const { return listening_; }
    QString title() const { return title_; }
    QString theme() const { return theme_; }
    int chapter() const { return chapter_; }
    int chapterCount() const { return static_cast<int>(text_.size()); }
    QString chapterTitle() const;
    QStringList paragraphs() const;
    bool paused() const { return paused_; }
    bool ended() const { return ended_; }
    bool unplayable() const { return unplayable_; }
    int spokenParagraph() const { return spoken_.paragraph; }
    int spokenStart() const { return spoken_.start; }
    int spokenEnd() const { return spoken_.end; }

signals:
    void changed();
    void playbackChanged();
    void spokenChanged();

private:
    void update();
    void listen(narration::StoryId story, const QString& title, const QString& theme);
    void onSoundEnded();
    void onSoundFailed();
    void onSoundPosition(qint64 position);

    struct Spoken {
        int paragraph = -1;
        int start = 0;
        int end = 0;
        bool operator==(const Spoken&) const = default;
    };
    // Where a sentence of the chapter on screen is, or nowhere
    Spoken find(const narration::SentenceTime& time) const;
    void show(const Spoken& spoken);

    narration::NarrationService& service_;
    IAudioPlayer& player_;
    const StorySource source_;
    int revision_ = 0;
    qlonglong choosing_ = 0;
    // The story and tone waiting for a yes to the download
    std::optional<std::pair<narration::StoryId, std::string>> pending_;
    qlonglong listening_ = 0;
    QString title_;
    QString theme_;
    std::vector<std::string> files_;  // One for each chapter
    std::vector<narration::ChapterText> text_;
    int chapter_ = 0;
    bool paused_ = false;
    bool ended_ = false;
    bool unplayable_ = false;
    std::vector<narration::SentenceTime> times_;  // Of the chapter; may be none
    Spoken spoken_;
};

}  // namespace littletales
