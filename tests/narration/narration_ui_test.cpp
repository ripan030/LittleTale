#include "fakes.h"

#include <QElapsedTimer>
#include <QAudioOutput>
#include <QDataStream>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QAudioDevice>
#include <QMediaDevices>
#include <QMediaPlayer>
#include <QQmlApplicationEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QtQml>
#include <QtQml/qqmlextensionplugin.h>

#include "avatar_feature.h"
#include "mock_app.h"
#include "narration/narration_feature.h"
#include "qt_story_view.h"
#include "qt_task_runner.h"
#include "ui/story_presenter.h"

Q_IMPORT_QML_PLUGIN(LittleTalesPlugin)

namespace littletales {
namespace {

// Mono, 16 bits, 24 kHz, and silent
void writeSilence(const QString& path, double seconds) {
    QByteArray wav;
    QDataStream out(&wav, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    const quint32 rate = 24000, bytes = static_cast<quint32>(rate * seconds) * 2;
    out.writeRawData("RIFF", 4);
    out << quint32(36 + bytes);
    out.writeRawData("WAVEfmt ", 8);
    out << quint32(16) << quint16(1) << quint16(1) << rate << quint32(rate * 2) << quint16(2)
        << quint16(16);
    out.writeRawData("data", 4);
    out << bytes;
    wav.append(QByteArray(bytes, 0));
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write(wav);
}

class FakePlayer final : public IAudioPlayer {
public:
    void play(const QUrl& sound) override {
        played << sound;
        playing = true;
    }
    void stop() override {
        ++stops;
        playing = false;
    }
    void pause() override { playing = false; }
    void resume() override { playing = true; }

    QList<QUrl> played;
    int stops = 0;
    bool playing = false;
};

// The real window over the mock story writer and a fake voice
class NarrationUiTest : public ::testing::Test {
protected:
    void SetUp() override {
        auto engine = std::make_unique<narration::FakeEngine>();
        auto voice = std::make_unique<narration::FakeModel>();
        speech_ = engine.get();
        model_ = voice.get();
        auto player = std::make_unique<FakePlayer>();
        player_ = player.get();
        std::string error;
        auto config = narration::loadConfig(PROJECT_ROOT_DIR "/config/narration.json", error);
        ASSERT_TRUE(config) << error;
        narration_ = std::make_unique<NarrationFeature>(
            folder_.path(), *config, std::move(engine), std::move(voice),
            std::move(player), storiesIn(app_.repository()));
        avatars_ = AvatarFeature::standard("", false);

        view_.setActions(&presenter_);
        presenter_.start();
        qmlRegisterSingletonInstance("LittleTales.Backend", 1, 0, "Story", &view_);
        qmlRegisterSingletonInstance("LittleTales.Backend", 1, 0, "Avatar", &avatars_->view());
        narration_->addTo(engine_);
        QObject::connect(&engine_, &QQmlEngine::warnings,
                         [this](const QList<QQmlError>& warnings) {
            for (const auto& warning : warnings) warnings_ << warning.toString();
        });
        engine_.load(QUrl("qrc:/LittleTales/Main.qml"));
        ASSERT_FALSE(engine_.rootObjects().isEmpty());
        window_ = qobject_cast<QQuickWindow*>(engine_.rootObjects().first());
        ASSERT_NE(window_, nullptr);
        settle();
    }

    void TearDown() override {
        speech_->hold(false);
        runner_.waitForDone();
        EXPECT_TRUE(warnings_.isEmpty()) << warnings_.join("\n").toStdString();
    }

    void settle() {
        runner_.waitForDone();
        for (int i = 0; i < 5; ++i) {
            QCoreApplication::processEvents();
            // What the window has unloaded goes, as it would in the app: its
            // shortcuts would otherwise clash with the new page's
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
    }

    bool until(const std::function<bool()>& done) {
        QElapsedTimer clock;
        clock.start();
        while (clock.elapsed() < 5000) {
            settle();
            if (done()) return true;
        }
        return false;
    }

    static void collect(QQuickItem* item, QList<QQuickItem*>& found) {
        for (QQuickItem* child : item->childItems()) {
            if (!child->isVisible()) continue;
            found.append(child);
            collect(child, found);
        }
    }

    // By objectName, or else by what it says
    QQuickItem* button(const QString& name) {
        QList<QQuickItem*> found;
        collect(window_->contentItem(), found);
        for (QQuickItem* item : found) {
            if (item->property("down").isValid() && item->objectName() == name) return item;
        }
        for (QQuickItem* item : found) {
            if (item->property("down").isValid() && item->property("text").toString() == name) {
                return item;
            }
        }
        return nullptr;
    }

    QString text(const QString& name) {
        QList<QQuickItem*> found;
        collect(window_->contentItem(), found);
        for (QQuickItem* item : found) {
            if (item->objectName() == name) return item->property("text").toString();
        }
        return {};
    }

    void click(const QString& name) {
        QQuickItem* item = button(name);
        ASSERT_NE(item, nullptr) << "No button: " << name.toStdString();
        ASSERT_TRUE(item->isEnabled()) << name.toStdString();
        ASSERT_TRUE(QMetaObject::invokeMethod(item, "clicked"));
        settle();
    }

    void press(int key) {
        QKeyEvent down(QEvent::KeyPress, key, Qt::NoModifier);
        QKeyEvent up(QEvent::KeyRelease, key, Qt::NoModifier);
        QCoreApplication::sendEvent(window_, &down);
        QCoreApplication::sendEvent(window_, &up);
        settle();
    }

    // Writes a story and reads it to the end
    void readToTheEnd() {
        view_.startStory(view_.themes().first().toMap().value("id").toString());
        settle();
        for (int i = 0; i < 12 && view_.screen() != "end"; ++i) {
            if (view_.screen() == "choices") {
                view_.choose(view_.choices().first().toMap().value("id").toString());
            } else {
                view_.next();
            }
            settle();
        }
        ASSERT_EQ(view_.screen(), "end");
        id_ = view_.storyId();
    }

    // ... and goes Home
    void finishAStory() {
        readToTheEnd();
        view_.goHome();
        settle();
        const auto stories = view_.library();
        ASSERT_FALSE(stories.isEmpty());
        const auto story = stories.first().toMap();
        id_ = story.value("id").toLongLong();
        title_ = story.value("title").toString();
    }

    // Makes the audio and opens the listening screen
    void listen() {
        finishAStory();
        click(play());
        click("Tone cheerful");
        ASSERT_TRUE(until([&] { return state() == "ready"; }));
        click(play());
        ASSERT_NE(button("pause"), nullptr);
    }

    QtNarrationView& narration() { return narration_->view(); }

    // The playing sound has got this far
    void playedTo(qint64 milliseconds) {
        player_->positioned(milliseconds);
        settle();
    }

    QQuickItem* scroller() { return all("spokenScroller").value(0); }
    double scrolled() { return scroller()->property("contentY").toDouble(); }

    void waitForTheGlide() {
        QElapsedTimer clock;
        clock.start();
        while (clock.elapsed() < 600) settle();
    }

    // A window too small for the chapter
    void makeCramped(int width = 520, int height = 720) {
        window_->resize(width, height);
        view_.setStorySize(40);
        settle();
    }

    // The highlight's first line, and how much of the words' area it is down
    double firstMarkInView() {
        const auto marks = all("spokenMark");
        return marks.isEmpty() ? -1000 : marks.first()->mapToItem(scroller(), QPointF()).y();
    }

    // Back to the top, far enough that the spoken sentence is out of view
    void turnTheWheel() {
        const QPointF at = scroller()->mapToScene(QPointF(scroller()->width() / 2,
                                                          scroller()->height() / 2));
        QWheelEvent wheel(at, window_->mapToGlobal(at), QPoint(), QPoint(0, 240), Qt::NoButton,
                          Qt::NoModifier, Qt::NoScrollPhase, false);
        for (int i = 0; i < 6; ++i) {
            wheel.setTimestamp(wheelTime_ += 50);  // As real events are stamped
            QCoreApplication::sendEvent(window_, &wheel);
            settle();
        }
        waitForTheGlide();
    }

    // The words highlighted now, or nothing
    QString spoken() {
        if (narration().spokenParagraph() < 0) return {};
        return narration().paragraphs()[narration().spokenParagraph()].mid(
            narration().spokenStart(), narration().spokenEnd() - narration().spokenStart());
    }

    // The visible items of this name, in the order they are drawn
    QList<QQuickItem*> all(const QString& name) {
        QList<QQuickItem*> found, named;
        collect(window_->contentItem(), found);
        for (QQuickItem* item : found) {
            if (item->objectName() == name) named << item;
        }
        return named;
    }

    // The file being played ends
    void endSound() {
        player_->ended();
        settle();
    }

    QString play() { return "Play " + title_; }
    QString note() { return text("Note " + title_); }
    QString state() { return narration_->view().info(id_).value("state").toString(); }

    // Set LITTLETALES_SCREENSHOTS to a folder to keep a picture
    void screenshot(const QString& name) {
        const QString folder = qEnvironmentVariable("LITTLETALES_SCREENSHOTS");
        if (folder.isEmpty()) return;
        QElapsedTimer fade;
        fade.start();
        while (fade.elapsed() < 400) QCoreApplication::processEvents();
        window_->grabWindow().save(folder + "/" + name + ".png");
    }

    narration::TempFolder folder_;
    FakePlayer* player_ = nullptr;
    quint64 wheelTime_ = 1000;
    AppContext app_{mockOptions()};
    narration::FakeEngine* speech_ = nullptr;
    narration::FakeModel* model_ = nullptr;
    std::unique_ptr<NarrationFeature> narration_;
    std::unique_ptr<AvatarFeature> avatars_;
    QtTaskRunner runner_;
    QtStoryView view_;
    StoryPresenter presenter_{app_.manager(),
                              app_.repository(),
                              app_.config(),
                              app_.child(),
                              view_,
                              runner_,
                              {},
                              StoryPresenter::kTimeLimit,
                              PresenterOptions{.storyDeleted = [this](std::int64_t id) {
                                  narration_->service().removeStory(id);
                              }}};
    qlonglong id_ = 0;
    QString title_;
    QStringList warnings_;
    QQmlApplicationEngine engine_;
    QQuickWindow* window_ = nullptr;
};

TEST_F(NarrationUiTest, MakingAStoryMakesNoAudio) {
    finishAStory();
    EXPECT_EQ(state(), "none");
    EXPECT_TRUE(speech_->made().empty());
    ASSERT_NE(button("Read " + title_), nullptr);
    ASSERT_NE(button(play()), nullptr);
    EXPECT_EQ(button(play())->property("text").toString(), "Play");
    screenshot("library_no_audio");
}

TEST_F(NarrationUiTest, PlayAsksForTheToneThenShowsEachState) {
    finishAStory();
    speech_->hold(true);
    click(play());
    ASSERT_NE(button("Tone bedtime"), nullptr);
    screenshot("tone_dialog");
    click("Tone bedtime");
    EXPECT_EQ(button("Tone bedtime"), nullptr);
    ASSERT_TRUE(until([&] { return state() == "making"; }));
    EXPECT_EQ(note(), "0 of 4 chapters");
    EXPECT_FALSE(button(play())->isEnabled());
    screenshot("library_making");
    speech_->hold(false);
    ASSERT_TRUE(until([&] { return state() == "ready"; }));
    EXPECT_EQ(note(), "Bedtime");
    EXPECT_TRUE(button(play())->isEnabled());
    EXPECT_EQ(speech_->voices().front().speakerId, 6);
    screenshot("library_ready");
}

TEST_F(NarrationUiTest, NotNowQueuesNothingAndDownloadGoesOn) {
    finishAStory();
    model_->present = false;
    model_->hold = true;
    click(play());
    click("Tone warm");
    ASSERT_NE(button("Download"), nullptr);
    screenshot("download_question");
    click("Not now");
    EXPECT_EQ(state(), "none");
    EXPECT_EQ(model_->downloads, 0);

    click(play());
    click("Tone warm");
    click("Download");
    ASSERT_TRUE(until([&] { return note() == "Getting the voice: 40%"; }));
    EXPECT_EQ(state(), "getting");
    screenshot("library_getting");
    model_->hold = false;
    ASSERT_TRUE(until([&] { return state() == "ready"; }));
    EXPECT_EQ(note(), "Warm");
}

TEST_F(NarrationUiTest, AFailedDownloadOrStoryCanBeTriedAgain) {
    finishAStory();
    model_->present = false;
    model_->works = false;
    click(play());
    click("Tone warm");
    click("Download");
    ASSERT_TRUE(until([&] { return state() == "downloadFailed"; }));
    EXPECT_EQ(note(), "Voice was not downloaded");
    model_->works = true;
    speech_->failLoad = true;
    click(play());
    ASSERT_TRUE(until([&] { return state() == "failed"; }));
    EXPECT_EQ(note(), "Audio was not made");
    screenshot("library_failed");
    speech_->failLoad = false;
    click(play());
    ASSERT_TRUE(until([&] { return state() == "ready"; }));
}

TEST_F(NarrationUiTest, HearPlaysThatTonesSampleAndEscapeLeaves) {
    finishAStory();
    click(play());
    click("Hear warm");
    click("Hear bedtime");
    ASSERT_EQ(player_->played.size(), 2);
    for (const QUrl& sound : player_->played) {
        EXPECT_TRUE(QFile::exists(":" + sound.path())) << sound.toString().toStdString();
    }
    const int stops = player_->stops;
    press(Qt::Key_Escape);
    EXPECT_EQ(button("Tone warm"), nullptr);
    EXPECT_GT(player_->stops, stops);
    EXPECT_EQ(state(), "none");
}

// Qt Multimedia itself, muted and set up as the app's player is. It needs an
// output and play(): loading alone fails with the GStreamer backend.
TEST_F(NarrationUiTest, QtMultimediaPlaysTheSamples) {
    if (QMediaDevices::audioOutputs().isEmpty()) GTEST_SKIP() << "No audio output";
    for (const char* tone : {"cheerful", "warm", "bedtime"}) {
        QAudioOutput output;
        output.setVolume(0);
        QMediaPlayer player;
        player.setAudioOutput(&output);
        player.setSource(QUrl(QString("qrc:/LittleTales/narration/sounds/%1.wav").arg(tone)));
        player.play();
        ASSERT_TRUE(until([&] { return player.duration() > 2000 && player.position() > 200; }))
            << tone << ": " << player.errorString().toStdString();
        player.stop();
    }
}

// Chapters follow one another only if the real player says when one ends. The
// file is silent.
TEST_F(NarrationUiTest, TheRealPlayerSaysWhenASoundEndsOrCannotBePlayed) {
    if (QMediaDevices::audioOutputs().isEmpty()) GTEST_SKIP() << "No audio output";
    const QString file = QString::fromStdString(folder_.path()) + "/silence.wav";
    writeSilence(file, 0.5);
    const auto player = makeAudioPlayer();
    int ended = 0, failed = 0;
    player->ended = [&] { ++ended; };
    player->failed = [&] { ++failed; };
    for (int n = 1; n <= 3; ++n) {  // One after another, as chapters are
        player->play(QUrl::fromLocalFile(file));
        ASSERT_TRUE(until([&] { return ended == n; })) << n;
    }
    EXPECT_EQ(failed, 0);
    player->play(QUrl::fromLocalFile(file + ".missing"));
    EXPECT_TRUE(until([&] { return failed > 0; }));
    EXPECT_EQ(ended, 3);
}

TEST_F(NarrationUiTest, AnUnfinishedStoryHasNoPlayButton) {
    view_.startStory(view_.themes().first().toMap().value("id").toString());
    settle();
    view_.goHome();
    settle();
    ASSERT_FALSE(view_.library().isEmpty());
    const QString title = view_.library().first().toMap().value("title").toString();
    EXPECT_NE(button("Read " + title), nullptr);
    EXPECT_EQ(button("Play " + title), nullptr);
}

TEST_F(NarrationUiTest, DeletingTheStoryRemovesItsAudio) {
    finishAStory();
    click(play());
    click("Tone cheerful");
    ASSERT_TRUE(until([&] { return state() == "ready"; }));
    view_.deleteStory(id_);
    settle();
    EXPECT_EQ(state(), "none");
    EXPECT_FALSE(std::filesystem::exists(folder_.path() + "/stories/" + std::to_string(id_)));
}

TEST_F(NarrationUiTest, StartingKeepsTheAudioOfStoriesThatExist) {
    finishAStory();
    click(play());
    click("Tone cheerful");
    ASSERT_TRUE(until([&] { return state() == "ready"; }));
    narration_->reconcile(app_.repository());
    EXPECT_EQ(state(), "ready");
    app_.repository().deleteStory(id_);
    narration_->reconcile(app_.repository());
    EXPECT_EQ(state(), "none");
}

TEST_F(NarrationUiTest, PlayOpensTheStoryAndEachChapterFollows) {
    listen();
    const auto text = narration_->service().text(id_);
    ASSERT_EQ(text.size(), 4u);
    for (int n = 1; n <= 4; ++n) {
        EXPECT_EQ(this->text("listenHeading"),
                  QString("Chapter %1: %2").arg(n).arg(QString::fromStdString(text[n - 1].title)));
        EXPECT_EQ(narration().paragraphs().size(),
                  static_cast<int>(text[n - 1].paragraphs.size()));
        EXPECT_TRUE(player_->played.last().toLocalFile().endsWith(
            QString("chapter_%1.wav").arg(n)));
        EXPECT_EQ(button("previousChapter") != nullptr, n > 1);
        EXPECT_EQ(button("nextChapter") != nullptr, n < 4);
        if (n == 2) screenshot("listening");
        endSound();
    }
    EXPECT_EQ(button("pause"), nullptr);
    ASSERT_NE(button("endHome"), nullptr);
    screenshot("listening_end");
    click("playAgain");
    EXPECT_EQ(narration().chapter(), 1);
    EXPECT_NE(button("pause"), nullptr);
}

TEST_F(NarrationUiTest, ChaptersCanBeJumpedAndPaused) {
    listen();
    click("nextChapter");
    click("nextChapter");
    EXPECT_EQ(narration().chapter(), 3);
    click("previousChapter");
    EXPECT_EQ(narration().chapter(), 2);
    click("pause");
    EXPECT_FALSE(player_->playing);
    EXPECT_EQ(button("pause")->property("text").toString(), "Resume");
    const auto sounds = player_->played.size();
    click("pause");
    EXPECT_TRUE(player_->playing);
    EXPECT_EQ(player_->played.size(), sounds);  // Goes on, not from the start
    click("pause");
    click("nextChapter");  // A new chapter plays even after a pause
    EXPECT_TRUE(player_->playing);
    EXPECT_EQ(button("pause")->property("text").toString(), "Pause");
}

TEST_F(NarrationUiTest, LeavingStopsTheSoundAndLeavesTheReadingAlone) {
    finishAStory();
    click(play());
    click("Tone cheerful");
    ASSERT_TRUE(until([&] { return state() == "ready"; }));
    const auto before = app_.repository().getStoryById(id_).value;
    const auto seen = app_.repository().getFeatures(id_).value;
    const int finishes = seen ? seen->finishes : 0;
    for (const bool escape : {false, true}) {
        SCOPED_TRACE(escape ? "Escape" : "Home");
        click(play());
        click("nextChapter");
        if (escape) press(Qt::Key_Escape);
        else click("listenHome");
        EXPECT_FALSE(player_->playing);
        EXPECT_EQ(narration().listening(), 0);
        EXPECT_EQ(view_.screen(), "home");
        EXPECT_NE(button(play()), nullptr);
        endSound();  // Late news of the stopped sound
        EXPECT_EQ(narration().listening(), 0);
    }
    const auto after = app_.repository().getStoryById(id_).value;
    EXPECT_EQ(after->last_page, before->last_page);
    const auto features = app_.repository().getFeatures(id_).value;
    EXPECT_EQ(features ? features->finishes : 0, finishes);
}

TEST_F(NarrationUiTest, AChapterThatCannotBePlayedSaysSo) {
    listen();
    player_->failed();
    settle();
    EXPECT_EQ(text("listenProblem"), "This chapter could not be played.");
    EXPECT_FALSE(button("pause")->isEnabled());
    std::filesystem::remove(narration_->service().audio(id_)[2]);
    click("nextChapter");
    EXPECT_EQ(text("listenProblem"), "");  // Chapter 2 is there
    click("nextChapter");
    EXPECT_EQ(narration().chapter(), 3);
    EXPECT_NE(text("listenProblem"), "");
}

TEST_F(NarrationUiTest, TheEndAsksAndAChoiceQueuesTheStory) {
    readToTheEnd();
    ASSERT_NE(button("Tone cheerful"), nullptr);
    EXPECT_FALSE(button("Tone cheerful")->property("quiet").toBool());  // The first time
    EXPECT_TRUE(button("Tone bedtime")->property("quiet").toBool());
    EXPECT_TRUE(speech_->made().empty());
    screenshot("end_question");
    click("Hear bedtime");
    EXPECT_EQ(player_->played.size(), 1);
    EXPECT_EQ(state(), "none");  // Hearing asks for nothing
    speech_->hold(true);
    click("Tone bedtime");
    EXPECT_EQ(button("Tone bedtime"), nullptr);
    EXPECT_EQ(text("audioNote"),
              "Making the Bedtime audio.\nPlay is in your library when it is ready.");
    screenshot("end_making");
    speech_->hold(false);
    ASSERT_TRUE(until([&] { return state() == "ready"; }));
    EXPECT_EQ(text("audioNote"), "The Bedtime audio is ready.\nPlay is in your library.");

    // The next story shows the tone chosen last
    click("Home");
    readToTheEnd();
    ASSERT_NE(button("Tone bedtime"), nullptr);
    EXPECT_FALSE(button("Tone bedtime")->property("quiet").toBool());
    EXPECT_TRUE(button("Tone cheerful")->property("quiet").toBool());
}

TEST_F(NarrationUiTest, LeavingTheEndWithoutAChoiceQueuesNothing) {
    readToTheEnd();
    click("Home");
    EXPECT_EQ(state(), "none");
    EXPECT_TRUE(speech_->made().empty());
}

TEST_F(NarrationUiTest, AStoryWithAudioIsNotAskedAboutAgain) {
    finishAStory();
    click(play());
    click("Tone warm");
    ASSERT_TRUE(until([&] { return state() == "ready"; }));
    view_.openStory(id_);
    settle();
    for (int i = 0; i < 12 && view_.screen() != "end"; ++i) {
        view_.next();
        settle();
    }
    ASSERT_EQ(view_.screen(), "end");
    EXPECT_EQ(button("Tone warm"), nullptr);
    EXPECT_EQ(text("audioNote"), "");
}

TEST_F(NarrationUiTest, TheEndAsksBeforeDownloadingTheVoice) {
    readToTheEnd();
    model_->present = false;
    click("Tone warm");
    ASSERT_NE(button("Download"), nullptr);
    screenshot("end_download");
    press(Qt::Key_Escape);
    EXPECT_EQ(button("Download"), nullptr);
    EXPECT_EQ(model_->downloads, 0);
    ASSERT_NE(button("Tone warm"), nullptr);  // Still asked
    click("Tone warm");
    click("Download");
    ASSERT_TRUE(until([&] { return state() == "ready"; }));
    EXPECT_EQ(model_->downloads, 1);
}

TEST_F(NarrationUiTest, TheSpokenSentenceIsHighlighted) {
    listen();
    const auto marks = [&] { return all("spokenMark"); };
    EXPECT_TRUE(marks().isEmpty());
    playedTo(500);  // The title
    EXPECT_EQ(spoken(), "");
    EXPECT_TRUE(marks().isEmpty());

    const auto parts = narration::sentences(
        narration_->service().text(id_)[0].paragraphs[0]);
    playedTo(1200);
    EXPECT_EQ(spoken(), QString::fromStdString(parts[0]));
    EXPECT_FALSE(marks().isEmpty());
    screenshot("highlight");
    const int second = narration().spokenParagraph();
    playedTo(2100);
    EXPECT_TRUE(narration().spokenParagraph() != second || narration().spokenStart() > 0);

    click("pause");
    const QString held = spoken();
    playedTo(3500);
    EXPECT_EQ(spoken(), held);
    click("pause");

    click("nextChapter");
    EXPECT_EQ(spoken(), "");
    playedTo(1200);
    EXPECT_EQ(spoken(), QString::fromStdString(narration::sentences(
                            narration_->service().text(id_)[1].paragraphs[0])[0]));
    click("nextChapter");
    click("nextChapter");
    playedTo(1200);
    endSound();
    EXPECT_EQ(spoken(), "");
    EXPECT_TRUE(marks().isEmpty());
}

// Where the highlight is drawn, against where the text says its characters are
TEST_F(NarrationUiTest, TheHighlightCoversItsWordsOnEveryLine) {
    listen();
    window_->resize(520, 720);
    view_.setStorySize(40);
    settle();
    playedTo(1200);
    const auto marks = all("spokenMark");
    ASSERT_GT(marks.size(), 1);  // It wraps
    QQuickItem* words = all("listenParagraph")[narration().spokenParagraph()];
    const auto character = [&](int at) {
        QRectF rectangle;
        QMetaObject::invokeMethod(words, "positionToRectangle", Q_RETURN_ARG(QRectF, rectangle),
                                  Q_ARG(int, at));
        return rectangle;
    };
    const QRectF first = character(narration().spokenStart());
    const QRectF last = character(narration().spokenEnd());
    EXPECT_NEAR(marks.first()->x() + 3, first.x(), 1);
    EXPECT_NEAR(marks.first()->y(), first.y(), 1);
    EXPECT_NEAR(marks.last()->y(), last.y(), 1);
    EXPECT_NEAR(marks.last()->x() + marks.last()->width() - 3, last.x(), 1);
    for (QQuickItem* mark : marks) EXPECT_LE(mark->x() + mark->width(), words->width() + 4);
    screenshot("highlight_wrapped");
}

TEST_F(NarrationUiTest, SpokenLinesStayBoldAndColoured) {
    listen();
    const QString marked = view_.markSpeech("\"Hello,\" she said.", QColor("#5b3bb5"));
    EXPECT_TRUE(marked.contains("<b>"));
    for (QQuickItem* words : all("listenParagraph")) {
        EXPECT_EQ(words->property("textFormat").toInt(), 1);  // Rich text
    }
}

TEST_F(NarrationUiTest, AudioWithoutTimesPlaysWithoutHighlight) {
    finishAStory();
    click(play());
    click("Tone cheerful");
    ASSERT_TRUE(until([&] { return state() == "ready"; }));
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder_.path())) {
        if (entry.path().string().ends_with(".times.json")) std::ofstream(entry.path()) << "no";
    }
    click(play());
    playedTo(1500);
    EXPECT_EQ(spoken(), "");
    EXPECT_TRUE(all("spokenMark").isEmpty());
    EXPECT_TRUE(player_->playing);
}

TEST_F(NarrationUiTest, TheRealPlayerReportsAFailureWhenThereIsNoOutput) {
    if (!QMediaDevices::audioOutputs().isEmpty()) GTEST_SKIP() << "There is an audio output";
    const QString file = QString::fromStdString(folder_.path()) + "/silence.wav";
    writeSilence(file, 0.5);
    const auto player = makeAudioPlayer();
    int failed = 0;
    player->failed = [&] { ++failed; };
    player->play(QUrl::fromLocalFile(file));
    EXPECT_EQ(failed, 0);  // Never from inside the call
    EXPECT_TRUE(until([&] { return failed == 1; }));
}

// The real player, as far as it can be checked without hearing it: how often it
// says where it is, on a silent file
TEST_F(NarrationUiTest, TheRealPlayerReportsItsPositionOftenEnough) {
    if (QMediaDevices::audioOutputs().isEmpty()) GTEST_SKIP() << "No audio output";
    const QString file = QString::fromStdString(folder_.path()) + "/silence.wav";
    writeSilence(file, 2);
    const auto player = makeAudioPlayer();
    QList<qint64> at;
    player->positioned = [&](qint64 position) {
        if (position > 0) at << position;
    };
    bool ended = false;
    player->ended = [&] { ended = true; };
    player->play(QUrl::fromLocalFile(file));
    ASSERT_TRUE(until([&] { return ended; }));
    ASSERT_GT(at.size(), 5);
    qint64 widest = at.first();
    for (int i = 1; i < at.size(); ++i) widest = std::max(widest, at[i] - at[i - 1]);
    RecordProperty("widest_gap_ms", static_cast<int>(widest));
    printf("widest gap between positions: %lld ms, %lld reports\n",
           static_cast<long long>(widest), static_cast<long long>(at.size()));
    EXPECT_LE(widest, 300);
}

// The fake voice gives the title a second, then each sentence the next one
TEST_F(NarrationUiTest, TheTextFollowsTheSpokenSentenceOutOfView) {
    listen();
    makeCramped();
    ASSERT_GT(scroller()->property("contentHeight").toDouble(), scroller()->height());
    playedTo(1200);
    waitForTheGlide();
    EXPECT_EQ(scrolled(), 0);  // Already in view
    playedTo(3200);
    waitForTheGlide();
    EXPECT_GT(scrolled(), 0);
    const double end = scroller()->property("contentHeight").toDouble() - scroller()->height();
    EXPECT_GE(firstMarkInView(), -1);
    EXPECT_LT(firstMarkInView(), scroller()->height());
    if (scrolled() < end - 1) EXPECT_LE(firstMarkInView(), scroller()->height() / 3 + 1);
    screenshot("highlight_scrolled");
    playedTo(1200);  // Back again
    waitForTheGlide();
    EXPECT_GE(firstMarkInView(), -1);

    click("nextChapter");
    EXPECT_EQ(scrolled(), 0);
}

TEST_F(NarrationUiTest, TheTextStaysPutWhilePausedAndAfterTheWheel) {
    listen();
    makeCramped();
    playedTo(3200);
    waitForTheGlide();
    const double followed = scrolled();
    ASSERT_GT(followed, 0);

    turnTheWheel();
    const double mine = scrolled();
    ASSERT_LT(mine, followed);
    playedTo(3400);
    click("pause");
    click("pause");
    waitForTheGlide();
    EXPECT_NEAR(scrolled(), mine, 1);
    // Five seconds on, it follows again
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < 5200) settle();
    EXPECT_GT(scrolled(), mine);

    click("pause");
    turnTheWheel();
    const double paused = scrolled();
    clock.restart();
    while (clock.elapsed() < 5200) settle();
    EXPECT_NEAR(scrolled(), paused, 1);
    click("pause");
    waitForTheGlide();
    EXPECT_GT(scrolled(), paused);
}

// The smallest window the app is tried at, with the largest text
TEST_F(NarrationUiTest, TheSpokenSentenceShowsInTheSmallestWindow) {
    listen();
    makeCramped(480, 400);
    view_.setStorySize(100);  // Cut to the largest allowed
    settle();
    for (const int at : {1200, 2200, 3200}) {
        playedTo(at);
        waitForTheGlide();
        ASSERT_FALSE(all("spokenMark").isEmpty());
        const double top =
            all("spokenMark").first()->mapToScene(QPointF()).y();
        const double footer = button("pause")->mapToScene(QPointF()).y();
        const double line = all("spokenMark").first()->height();
        EXPECT_GE(firstMarkInView(), -1) << at;
        EXPECT_LE(top + line, footer) << at;
    }
    screenshot("highlight_smallest");
}

TEST_F(NarrationUiTest, WithoutTimesNothingScrollsByItself) {
    finishAStory();
    click(play());
    click("Tone cheerful");
    ASSERT_TRUE(until([&] { return state() == "ready"; }));
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder_.path())) {
        if (entry.path().string().ends_with(".times.json")) std::ofstream(entry.path()) << "no";
    }
    click(play());
    makeCramped();
    playedTo(3200);
    waitForTheGlide();
    EXPECT_EQ(scrolled(), 0);
}

}  // namespace
}  // namespace littletales

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle("Basic");
    littletales::useAppFont();
    littletales::useSteadyAudioBackend();  // As the app does
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
