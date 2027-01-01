#include <gtest/gtest.h>

#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QtQml>
#include <QtQml/qqmlextensionplugin.h>

#include <algorithm>
#include <random>
#include <thread>

#include "app/app_context.h"
#include "avatar_feature.h"
#include "avatar/curl_model_downloader.h"
#include "mock_app.h"
#include "library_model.h"
#include "qt_story_view.h"
#include "qt_task_runner.h"
#include "ui/story_presenter.h"

Q_IMPORT_QML_PLUGIN(LittleTalesPlugin)

using namespace littletales;

namespace {

// Every visible item under `item`. Loaded pages are visual children, which
// QObject::findChild does not reach.
void collect(QQuickItem* item, QList<QQuickItem*>& found) {
    for (QQuickItem* child : item->childItems()) {
        if (!child->isVisible()) continue;
        found.append(child);
        collect(child, found);
    }
}

}  // namespace

TEST(QtTaskRunnerTest, WorksOffTheUiThreadAndFinishesOnIt) {
    QtTaskRunner runner;
    const auto ui = std::this_thread::get_id();
    std::thread::id worked, finished;

    runner.run([&]() -> ITaskRunner::Done {
        worked = std::this_thread::get_id();
        return [&] { finished = std::this_thread::get_id(); };
    });
    runner.waitForDone();
    EXPECT_EQ(finished, std::thread::id{});  // Waits for the event loop
    QCoreApplication::processEvents();

    EXPECT_NE(worked, ui);
    EXPECT_EQ(finished, ui);
}

// As main() does when the window closes: the event loop has stopped by then
TEST(QtTaskRunnerTest, ClosingWhileAStoryIsWrittenLeavesNoDraft) {
    AppOptions options = mockOptions();
    options.dummy_delay = std::chrono::seconds(30);  // Cancelling cuts it short
    AppContext app(options);
    QtTaskRunner runner;
    QtStoryView view;
    StoryPresenter presenter(app.manager(), app.repository(), app.config(), app.child(), view,
                             runner);
    presenter.start();
    presenter.startStory("magical_forest");

    presenter.cancel();
    runner.finish();

    const auto left = app.repository().getRecoverableStories(app.child().id);
    ASSERT_TRUE(left.ok) << left.message;
    EXPECT_TRUE(left.value.empty());
}

namespace {

QVariant libraryEntry(int id, bool favourite = false) {
    return QVariantMap{{"id", static_cast<qlonglong>(id)}, {"favourite", favourite}};
}

// Follows a model by its signals alone, as QML does
class Follower {
public:
    explicit Follower(LibraryModel& model) {
        const auto entry = [&model](int row) {
            return model.data(model.index(row), model.roleNames().key("entry"));
        };
        QObject::connect(&model, &LibraryModel::rowsInserted,
                         [this, entry](const QModelIndex&, int first, int) {
            seen.insert(first, entry(first));
            ++steps;
        });
        QObject::connect(&model, &LibraryModel::rowsRemoved,
                         [this](const QModelIndex&, int first, int) {
            seen.removeAt(first);
            ++steps;
        });
        QObject::connect(&model, &LibraryModel::rowsMoved,
                         [this](const QModelIndex&, int from, int, const QModelIndex&, int to) {
            seen.move(from, to > from ? to - 1 : to);
            ++steps;
        });
        QObject::connect(&model, &LibraryModel::dataChanged,
                         [this, entry](const QModelIndex& at) {
            seen[at.row()] = entry(at.row());
            ++steps;
        });
    }

    QVariantList seen;
    int steps = 0;
};

}  // namespace

TEST(LibraryModelTest, MarkingAStoryIsOneMoveAndOneChange) {
    LibraryModel model;
    Follower follower(model);
    const QVariantList plain{libraryEntry(1), libraryEntry(2), libraryEntry(3), libraryEntry(4)};
    const QVariantList marked{libraryEntry(4, true), libraryEntry(1), libraryEntry(2),
                              libraryEntry(3)};
    model.update(plain);

    for (const QVariantList& next : {marked, plain}) {  // To the top, and back down
        follower.steps = 0;
        model.update(next);
        EXPECT_EQ(follower.steps, 2);
        EXPECT_EQ(follower.seen, next);
    }
    follower.steps = 0;
    model.update(plain);
    EXPECT_EQ(follower.steps, 0);
}

TEST(LibraryModelTest, ItsSignalsAlwaysLeadToTheNewList) {
    std::mt19937 random(1);
    LibraryModel model;
    Follower follower(model);
    for (int round = 0; round < 500; ++round) {
        std::vector<int> ids{1, 2, 3, 4, 5, 6, 7, 8};
        std::shuffle(ids.begin(), ids.end(), random);
        ids.resize(random() % 9);
        QVariantList next;
        for (const int id : ids) next.append(libraryEntry(id, random() % 2 == 0));
        model.update(next);
        ASSERT_EQ(model.stories(), next) << "Round " << round;
        ASSERT_EQ(follower.seen, next) << "Round " << round;
    }
}

class QtUiTest : public ::testing::Test {
protected:
    explicit QtUiTest(const AppOptions& options = mockOptions()) : app_(options) {}

    void SetUp() override {
        view_.setActions(&presenter_);
        presenter_.start();
        qmlRegisterSingletonInstance("LittleTales.Backend", 1, 0, "Story", &view_);
        qmlRegisterSingletonInstance("LittleTales.Backend", 1, 0, "Avatar", &avatars_.view());
        engine_.addImageProvider("avatar", avatars_.makeImageProvider());
        QObject::connect(&engine_, &QQmlEngine::warnings,
                         [this](const QList<QQmlError>& warnings) {
            for (const auto& warning : warnings) warnings_ << warning.toString();
        });
        engine_.load(QUrl("qrc:/LittleTales/Main.qml"));
        ASSERT_FALSE(engine_.rootObjects().isEmpty());
        window_ = qobject_cast<QQuickWindow*>(engine_.rootObjects().first());
        ASSERT_NE(window_, nullptr);
    }

    void TearDown() override {
        runner_.waitForDone();
        EXPECT_TRUE(warnings_.isEmpty()) << warnings_.join("\n").toStdString();
    }

    QList<QQuickItem*> items() {
        QList<QQuickItem*> found;
        collect(window_->contentItem(), found);
        return found;
    }

    bool shows(const QString& text) {
        for (QQuickItem* item : items()) {
            if (item->property("text").toString().contains(text)) return true;
        }
        return false;
    }

    void click(const QString& label) {
        QQuickItem* item = button(label);
        ASSERT_NE(item, nullptr) << "No button: " << label.toStdString();
        ASSERT_TRUE(item->isEnabled()) << label.toStdString();
        ASSERT_TRUE(QMetaObject::invokeMethod(item, "clicked"));
        settle();
    }

    QQuickItem* button(const QString& label) {
        for (QQuickItem* item : items()) {
            // Only buttons have `down`
            // A button sharing its words with others has an objectName instead
            if (item->property("down").isValid() &&
                (item->property("text").toString() == label || item->objectName() == label)) {
                return item;
            }
        }
        return nullptr;
    }

    // Lays the window out at a new size
    void resize(int width, int height) {
        window_->resize(width, height);
        for (int i = 0; i < 5; ++i) QCoreApplication::processEvents();
    }

    bool insideWindow(const QString& label) {
        QQuickItem* item = button(label);
        if (!item) return false;
        const QRectF rect = item->mapRectToScene(item->boundingRect());
        return QRectF(0, 0, window_->width(), window_->height()).contains(rect);
    }

    void press(Qt::Key key) {
        QKeyEvent down(QEvent::KeyPress, key, Qt::NoModifier);
        QCoreApplication::sendEvent(window_, &down);
        settle();
    }

    // Lets the worker finish and the UI catch up
    void settle() {
        runner_.waitForDone();
        QCoreApplication::processEvents();
        checkPlainText();
        saveScreenshot();
    }

    void checkPlainText() {
        for (QQuickItem* item : items()) {
            const QVariant format = item->property("textFormat");
            // A text field's placeholder is Qt's own item, showing fixed words
            const bool placeholder =
                QByteArray(item->metaObject()->className()).contains("Placeholder");
            if (format.isValid() && !placeholder && item->objectName() != "storyParagraph") {
                EXPECT_EQ(format.toInt(), static_cast<int>(Qt::PlainText))
                    << item->property("text").toString().toStdString();
            }
        }
    }

    // Set LITTLETALES_SCREENSHOTS to a folder to keep a picture of each step
    void saveScreenshot() {
        const QString folder = qEnvironmentVariable("LITTLETALES_SCREENSHOTS");
        if (folder.isEmpty()) return;
        // Let the fade-in finish first
        QElapsedTimer fade;
        fade.start();
        while (fade.elapsed() < 400) QCoreApplication::processEvents();
        window_->grabWindow().save(
            QString("%1/%2-%3.png").arg(folder).arg(++shot_, 2, 10, QChar('0'))
                .arg(view_.screen()));
    }

    AppContext app_;
    AvatarFeature avatars_{"", {}, std::make_unique<avatar::CurlModelDownloader>(fileSha256)};
    QtTaskRunner runner_;
    QtStoryView view_;
    StoryPresenter presenter_{app_.manager(), app_.repository(), app_.config(),
                              app_.child(), view_, runner_, {}, StoryPresenter::kTimeLimit,
                              {app_.recommender(), 1}};
    QStringList warnings_;
    QQmlApplicationEngine engine_;
    QQuickWindow* window_ = nullptr;
    int shot_ = 0;
};

TEST_F(QtUiTest, AStoryCanBeReadThroughByClicking) {
    settle();
    ASSERT_TRUE(shows("Story time with "));
    ASSERT_FALSE(view_.themes().isEmpty());
    click("Make your first story");
    click(view_.themes().first().toMap().value("name").toString());

    ASSERT_TRUE(shows("Chapter 1: "));
    click("Next page");
    ASSERT_TRUE(shows("Chapter 2: "));
    click("Back");
    ASSERT_TRUE(shows("Chapter 1: "));
    click("Next page");
    click("Next page");

    ASSERT_EQ(view_.screen(), "choices");
    click(view_.choices().last().toMap().value("label").toString());
    ASSERT_EQ(view_.screen(), "choices");  // Picking alone sends nothing
    click("Continue story");

    ASSERT_TRUE(shows("Chapter 3: The Wise Owl's Teacup"));
    click("Next page");
    click("Next page");
    ASSERT_TRUE(shows("The End"));

    click("Home");
    click(view_.library().first().toMap().value("title").toString());
    EXPECT_TRUE(shows("Chapter 1: "));
}

TEST_F(QtUiTest, ProblemScreenOffersRetryOnlyWhenItCanHelp) {
    view_.showProblem({"<b>Oh no</b>", true});
    settle();
    EXPECT_TRUE(shows("<b>Oh no</b>"));  // Shown as written, not as bold
    EXPECT_TRUE(shows("Try again"));

    view_.showProblem({"Oh no", false});
    settle();
    EXPECT_FALSE(shows("Try again"));
}

TEST_F(QtUiTest, SpokenLinesAreMarkedAndStoryTextStaysText) {
    const QString marked = view_.markSpeech("\"<img src=x>\" said Pip's frog.", QColor("#ff0000"));
    EXPECT_EQ(marked, "<b><font color=\"#ff0000\">&quot;&lt;img src=x&gt;&quot;</font></b> said Pip's frog.");
    EXPECT_EQ(view_.markSpeech(QString::fromUtf8("\u201CHi,\u201D she said."), QColor("#ff0000")),
              QString::fromUtf8("<b><font color=\"#ff0000\">\u201CHi,\u201D</font></b> she said."));
}

TEST_F(QtUiTest, SpokenLinesInSingleQuotesAreMarkedButApostrophesAreNot) {
    // [ and ] stand for the start and end of the marking
    const auto marked = [this](const char* paragraph) {
        return view_.markSpeech(QString::fromUtf8(paragraph), QColor("#ff0000"))
            .replace("<b><font color=\"#ff0000\">", "[")
            .replace("</font></b>", "]")
            .toStdString();
    };
    // From a real story
    EXPECT_EQ(marked("She sat. 'Why are you quiet?' she asked. 'I am too shy,' he whispered. "
                     "'Now, I'm afraid I will squeak.'"),
              "She sat. ['Why are you quiet?'] she asked. ['I am too shy,'] he whispered. "
              "['Now, I'm afraid I will squeak.']");
    EXPECT_EQ(marked("'Hello', she said. 'Come here.'"), "['Hello'], she said. ['Come here.']");
    EXPECT_EQ(marked("'That is Pip's nest!' she said."), "['That is Pip's nest!'] she said.");
    EXPECT_EQ(marked("\u2018It\u2019s here,\u2019 he said."), "[\u2018It\u2019s here,\u2019] he said.");
    EXPECT_EQ(marked("'\u0906\u0913 \u0916\u0947\u0932\u0947\u0902\u0964' said Asha."),
              "['\u0906\u0913 \u0916\u0947\u0932\u0947\u0902\u0964'] said Asha.");
    // Inside double quotes there is one marking, not two
    EXPECT_EQ(marked("\"He said 'stop!' to me,\" said Pip."),
              "[&quot;He said 'stop!' to me,&quot;] said Pip.");

    for (const char* plain : {"Pip's tail and the birds' nest, which wasn't Asha's.",
                              "The squirrels' tree. The birds' song.", "He didn't stop."}) {
        EXPECT_EQ(marked(plain), plain);
    }
}

TEST_F(QtUiTest, TextSizeAndNightColoursChangeWithoutTurningThePage) {
    view_.showPage({"Title", "Trees", {"\"Hello,\" said Pip."}, 1, false, "magical_forest", 4});
    settle();
    int turns = 0;
    QObject::connect(&view_, &QtStoryView::changed, [&turns] { ++turns; });
    const int size = view_.storySize();
    click("A+");
    EXPECT_GT(view_.storySize(), size);
    EXPECT_TRUE(view_.night());  // Dark mode is on unless turned off
    click("Day");
    EXPECT_FALSE(view_.night());
    EXPECT_NE(button("Night"), nullptr);
    EXPECT_EQ(turns, 0);
}

TEST_F(QtUiTest, AnUnknownPictureBecomesTheStar) {
    view_.showChoices({"Which?", {{"A", "One", "boat"}, {"B", "Two", "../Main"}}});
    settle();
    EXPECT_EQ(view_.choices()[0].toMap().value("picture").toString(), "boat");
    EXPECT_EQ(view_.choices()[1].toMap().value("picture").toString(), "star");
}

TEST_F(QtUiTest, TheBundledFontAndIconsAreInTheProgram) {
    EXPECT_TRUE(useAppFont());
    EXPECT_EQ(QGuiApplication::font().family(), "Baloo 2");
    for (const char* name : {"home", "back", "next", "moon", "sun", "retry", "plus",
                             "star", "star-filled", "trash", "more", "settings"}) {
        EXPECT_TRUE(QFile::exists(QString(":/LittleTales/icons/%1.svg").arg(name))) << name;
    }
}

TEST_F(QtUiTest, BusyScreenShowsTheMessage) {
    view_.showBusy("Writing your story...");
    settle();
    EXPECT_TRUE(shows("Writing your story..."));
    EXPECT_EQ(button("Cancel"), nullptr);  // Nothing to stop
}

TEST_F(QtUiTest, BusyScreenOffersCancelWithoutFocusingIt) {
    view_.showBusy("Writing your story...", true);
    settle();
    ASSERT_NE(button("Cancel"), nullptr);
    EXPECT_FALSE(button("Cancel")->hasActiveFocus());
    resize(480, 400);
    EXPECT_TRUE(insideWindow("Cancel"));
}

// A model that takes longer than the test is allowed to
class SlowModelQtUiTest : public QtUiTest {
protected:
    SlowModelQtUiTest() : QtUiTest(slow()) {}
    static AppOptions slow() {
        AppOptions options = mockOptions();
        options.dummy_delay = std::chrono::seconds(50);
        return options;
    }
};

TEST_F(SlowModelQtUiTest, CancelReturnsHomeWhileAStoryIsBeingWritten) {
    settle();
    click("Make your first story");
    // Not click(), which would wait for the story
    const QString theme = view_.themes().first().toMap().value("name").toString();
    ASSERT_NE(button(theme), nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(button(theme), "clicked"));
    QCoreApplication::processEvents();
    ASSERT_EQ(view_.screen(), "busy");

    click("Cancel");
    EXPECT_EQ(view_.screen(), "home");
    EXPECT_TRUE(view_.library().isEmpty());
}

TEST_F(QtUiTest, AParentCanMakeAThemeFromAnExampleAndDeleteIt) {
    resize(1100, 720);
    settle();
    click("Make your first story");
    ASSERT_NE(button("Add your own"), nullptr);
    click("Add your own");
    ASSERT_TRUE(shows("New theme"));
    ASSERT_TRUE(shows("Try an example"));
    // The whole form fits the usual window, with nothing to scroll to
    resize(1100, 720);
    for (const char* label : {"Picture leaf", "Save theme"}) {
        ASSERT_TRUE(insideWindow(label)) << label;
    }
    const QRectF picture = button("Picture leaf")->mapRectToScene(
        button("Picture leaf")->boundingRect());
    const QRectF save = button("Save theme")->mapRectToScene(button("Save theme")->boundingRect());
    EXPECT_LT(picture.bottom(), save.top());
    // Tab leaves the description, as it does a one-line field
    QQuickItem* description = nullptr;
    for (QQuickItem* item : items()) {
        if (item->objectName() == "themeSetting") description = item;
    }
    ASSERT_NE(description, nullptr);
    description->forceActiveFocus(Qt::TabFocusReason);
    press(Qt::Key_Tab);
    EXPECT_TRUE(button("Gentle")->hasActiveFocus());

    // In the smallest window the buttons stay in view
    resize(480, 400);
    EXPECT_TRUE(insideWindow("Save theme"));
    EXPECT_TRUE(insideWindow("Cancel"));
    settle();
    resize(1100, 720);

    click("Save theme");
    ASSERT_TRUE(shows("Give the theme a name."));

    click("Nani's Village");
    click("Save theme");
    ASSERT_TRUE(shows("Pick an adventure"));
    // Every tile has its own place
    QList<QRectF> tiles;
    for (const QString label : {"Magical Garden", "Trip to the Moon", "Nani's Village",
                                "Add your own"}) {
        ASSERT_NE(button(label), nullptr) << label.toStdString();
        const QRectF tile = button(label)->mapRectToScene(button(label)->boundingRect());
        for (const QRectF& other : tiles) {
            EXPECT_FALSE(tile.intersects(other)) << label.toStdString();
        }
        tiles.append(tile);
    }

    click("Back");
    click("Settings");
    ASSERT_TRUE(shows("My themes"));
    click("Edit theme Nani's Village");
    ASSERT_TRUE(shows("Edit theme"));
    EXPECT_FALSE(shows("Try an example"));
    click("Save theme");  // Saving from Settings returns there
    ASSERT_TRUE(shows("My themes"));
    click("Delete theme Nani's Village");
    ASSERT_TRUE(shows("Stories already made with it are kept."));
    click("Confirm delete");
    EXPECT_TRUE(view_.ownThemes().isEmpty());
}

TEST_F(QtUiTest, FitsTheSmallestWindow) {
    const std::string words = "Follow the silver stones all the way down to the river. ";
    resize(480, 400);

    view_.showPage({"A long story title for a small window", "Trees", {words + words + words}, 2, true});
    settle();
    resize(480, 400);
    for (const char* label : {"Back", "Home", "Next page"}) {
        ASSERT_TRUE(insideWindow(label)) << label;
        QQuickItem* content = button(label)->property("contentItem").value<QQuickItem*>();
        const QObject* shown = content->findChild<QObject*>("label");
        EXPECT_EQ(shown->property("lineCount").toInt(), 1) << label;
    }

    view_.showChoices({"Which way?", {{"A", words + words}, {"B", words + words}}});
    settle();
    resize(480, 400);
    EXPECT_TRUE(insideWindow("Back"));
    EXPECT_TRUE(insideWindow("Home"));
    QQuickItem* bar = nullptr;
    for (QQuickItem* item : items()) {
        if (item->objectName() == "scrollBar") bar = item;
    }
    ASSERT_NE(bar, nullptr);  // There is more below, and it shows
    EXPECT_EQ(bar->property("policy").toInt(), static_cast<int>(Qt::ScrollBarAlwaysOn));
}

TEST_F(QtUiTest, TabScrollsTheFocusedChoiceIntoView) {
    const std::string words = "Follow the silver stones all the way down to the river. ";
    view_.showChoices({"Which way?", {{"A", words + words}, {"B", words + "Then rest."}}});
    settle();
    resize(480, 400);
    const QString second = QString::fromStdString(words + "Then rest.");
    ASSERT_FALSE(insideWindow(second));

    press(Qt::Key_Tab);
    press(Qt::Key_Tab);
    ASSERT_EQ(window_->activeFocusItem(), button(second));
    EXPECT_TRUE(insideWindow(second));
}

TEST_F(QtUiTest, EnterWorksWithoutPressingTabButNeverPicksAPath) {
    settle();
    press(Qt::Key_Return);  // "Make your first story" has focus
    press(Qt::Key_Return);  // The first theme has focus
    ASSERT_EQ(view_.screen(), "page");
    press(Qt::Key_Return);  // Next has focus
    ASSERT_TRUE(shows("Chapter 2: "));
    press(Qt::Key_Return);
    ASSERT_EQ(view_.screen(), "choices");
    press(Qt::Key_Return);
    EXPECT_EQ(view_.screen(), "choices");
}

TEST_F(QtUiTest, AFirstVisitOffersOnlyToMakeAStory) {
    settle();
    EXPECT_TRUE(shows("No stories yet"));
    EXPECT_EQ(button("New story"), nullptr);
    EXPECT_EQ(button("Continue"), nullptr);
    click("Make your first story");
    ASSERT_TRUE(shows("Pick an adventure"));
    press(Qt::Key_Escape);
    EXPECT_TRUE(shows("No stories yet"));
}

TEST_F(QtUiTest, AnUnfinishedStoryCanBeContinuedFromHome) {
    settle();
    click("Make your first story");
    click(view_.themes().first().toMap().value("name").toString());
    click("Next page");
    click("Home");  // Before choosing, so the story is unfinished
    EXPECT_TRUE(shows("Chapter 2 of 4"));
    click("Continue");
    EXPECT_TRUE(shows("Chapter 2: "));
}

// No narration is registered here, as in a build without it
TEST_F(QtUiTest, WithoutNarrationATileIsAsItWas) {
    view_.showHome({"Asha", {}, {{2, "Second", "magical_forest", "2026-12-20T10:00:00Z"}}, {}});
    settle();
    EXPECT_NE(button("Second"), nullptr);
    EXPECT_EQ(button("Read Second"), nullptr);
    EXPECT_EQ(button("Play Second"), nullptr);
}

TEST_F(QtUiTest, TheLibraryFillsWideAndSmallWindows) {
    view_.showHome({"Asha", {}, {{2, "Second", "magical_forest", "2026-12-20T10:00:00Z"}},
                    {{1, "A rather long title for the story to continue", "magical_forest",
                      "2026-12-21T10:00:00Z"}}});
    settle();
    resize(1100, 720);
    EXPECT_GT(button("Second")->width(), 200);
    EXPECT_TRUE(insideWindow("Second"));  // The header leaves room for it
    resize(480, 400);
    settle();
    resize(480, 400);
    for (const char* label : {"New story", "Continue"}) {
        const QQuickItem* item = button(label);
        const QRectF rect = item->mapRectToScene(item->boundingRect());
        EXPECT_GE(rect.left(), 0) << label;
        EXPECT_LE(rect.right(), 480) << label;
    }
}

TEST_F(QtUiTest, ContinueHasFocusWhileAStoryIsInProgress) {
    settle();
    press(Qt::Key_Return);
    press(Qt::Key_Return);
    press(Qt::Key_Return);  // Chapter 2
    click("Home");
    press(Qt::Key_Return);
    EXPECT_TRUE(shows("Chapter 2: "));
}

TEST_F(QtUiTest, AShortWindowShowsCoversWithoutScrolling) {
    view_.showHome({"Asha", {}, {},
                    {{1, "A story", "magical_forest", "2026-12-21T10:00:00Z", false, true, 1}}, 4});
    settle();
    resize(480, 400);
    EXPECT_FALSE(shows("Continue last story"));
    const QQuickItem* cover = button("A story");
    ASSERT_NE(cover, nullptr);
    // At least the top of the picture
    EXPECT_LT(cover->mapRectToScene(cover->boundingRect()).top(), 340);
}

TEST_F(QtUiTest, FavouritesComeFirst) {
    view_.showHome({"Asha", {}, {{1, "Older", "magical_forest", "2026-12-01T10:00:00Z", true},
                                 {2, "Newer", "magical_forest", "2026-12-20T10:00:00Z"}}, {}});
    settle();
    ASSERT_EQ(view_.library().size(), 2);
    EXPECT_EQ(view_.library()[0].toMap().value("title").toString(), "Older");
    EXPECT_EQ(view_.library()[1].toMap().value("date").toString(), "20 Dec");
}

TEST_F(QtUiTest, MarkingAStoryMovesItsTileAndKeepsTheOthers) {
    const auto home = [](bool favourite) {
        HomeScreen screen;
        screen.child_name = "Asha";
        screen.finished = {{1, "First", "magical_forest", "2026-12-20T10:00:00Z"},
                           {2, "Second", "magical_forest", "2026-12-19T10:00:00Z"},
                           {3, "Third", "magical_forest", "2026-12-18T10:00:00Z", favourite}};
        return screen;
    };
    const auto place = [this](const QString& title) {
        return button(title)->mapToScene(QPointF(0, 0));
    };
    resize(1100, 720);
    view_.showHome(home(false));
    settle();
    resize(1100, 720);
    const QList<QQuickItem*> tiles{button("First"), button("Second"), button("Third")};
    ASSERT_FALSE(tiles.contains(nullptr));
    const QPointF first = place("First"), second = place("Second"), third = place("Third");
    ASSERT_LT(first.x(), second.x());
    button("Favourite Third")->forceActiveFocus(Qt::TabFocusReason);

    view_.showHome(home(true));
    settle();
    resize(1100, 720);
    EXPECT_EQ(place("Third"), first);
    EXPECT_EQ(place("First"), second);
    EXPECT_EQ(place("Second"), third);
    EXPECT_EQ((QList<QQuickItem*>{button("First"), button("Second"), button("Third")}), tiles);
    // The keyboard stays on the star
    ASSERT_NE(button("Unfavourite Third"), nullptr);
    EXPECT_TRUE(button("Unfavourite Third")->hasActiveFocus());

    view_.showHome(home(false));
    settle();
    resize(1100, 720);
    EXPECT_EQ(place("First"), first);
    EXPECT_EQ(place("Second"), second);
    EXPECT_EQ(place("Third"), third);
}

TEST_F(QtUiTest, AStoryCanBeMarkedAndDeletedOnlyAfterAsking) {
    settle();
    click("Make your first story");
    click(view_.themes().first().toMap().value("name").toString());
    click("Home");
    const QString title = view_.library().first().toMap().value("title").toString();

    click("Favourite " + title);
    EXPECT_NE(button("Unfavourite " + title), nullptr);

    EXPECT_EQ(button("Delete story"), nullptr);  // Behind the menu
    click("More options for " + title);
    click("Delete story");
    click("Keep it");
    ASSERT_EQ(view_.library().size(), 1);
    click("More options for " + title);
    press(Qt::Key_Down);    // From "Info", which has focus
    press(Qt::Key_Return);
    click("Delete");
    EXPECT_TRUE(view_.library().isEmpty());
    EXPECT_TRUE(shows("No stories yet"));
}

TEST_F(QtUiTest, InfoAndSettingsShowTokensAndCost) {
    settle();
    click("Settings");
    EXPECT_TRUE(shows("Nothing yet"));
    click("Back");
    click("Make your first story");
    click(view_.themes().first().toMap().value("name").toString());
    click("Home");
    const auto entry = view_.library().first().toMap();
    const QString title = entry.value("title").toString();
    const auto id = entry.value("id").toLongLong();

    click("More options for " + title);
    click("Info");
    EXPECT_TRUE(shows("Chapters 1"));
    EXPECT_TRUE(shows("no price"));  // The mock models have none
    click("Close");

    auto& repository = app_.repository();
    repository.recordUsage({id, 1, 1, UsageRole::Writer,
                            {"gemini-3.5-flash-lite", 6210, 0, 1540, 300}});
    repository.recordUsage({id, 1, 1, UsageRole::Judge, {"gemini-decision-2", 2930, 0, 0, 0}});
    click("More options for " + title);
    click("Info");
    EXPECT_TRUE(shows("$0.0065"));
    EXPECT_TRUE(shows("$0.0003"));
    EXPECT_TRUE(shows("Total, at least"));
    resize(480, 400);
    settle();
    EXPECT_TRUE(insideWindow("Close"));
    press(Qt::Key_Escape);
    EXPECT_EQ(button("Close"), nullptr);

    resize(1100, 720);
    click("More options for " + title);
    click("Delete story");
    click("Delete");
    click("Settings");
    EXPECT_TRUE(shows("$0.0065"));  // What was spent stays
    resize(1100, 2000);
    settle();
    resize(480, 2000);
    settle();
}

TEST_F(QtUiTest, AParentAddsSwitchesAndDeletesProfiles) {
    settle();
    const QString first = view_.childName();
    click("Story time with " + first);
    ASSERT_EQ(view_.screen(), "profiles");

    click("New profile");
    click("Create profile");  // No name yet
    EXPECT_TRUE(shows("Child name must be between"));
    for (QQuickItem* item : items()) {
        if (item->objectName() == "nameField") item->setProperty("text", "Arjun");
    }
    click("he");
    click("Create profile");
    ASSERT_EQ(view_.screen(), "home");
    EXPECT_EQ(view_.childName(), "Arjun");
    ASSERT_EQ(view_.profiles().size(), 2);
    EXPECT_EQ(view_.profiles()[1].toMap().value("pronoun").toString(), "he");

    click("Settings");
    click("Delete Arjun");
    click("Keep it");
    ASSERT_EQ(view_.profiles().size(), 2);
    click("Delete Arjun");
    click("Confirm delete");
    ASSERT_EQ(view_.screen(), "profiles");  // The child in use is gone
    EXPECT_EQ(view_.profiles().size(), 1);
}

TEST_F(QtUiTest, SettingsEditsAProfileAndTurnsDarkModeOff) {
    settle();
    click("Settings");
    click("Dark mode");
    EXPECT_FALSE(view_.night());

    click("Edit " + view_.childName());
    click("Older");
    click("Save");
    EXPECT_EQ(view_.profiles()[0].toMap().value("age").toInt(), 6);
    EXPECT_TRUE(shows("6 years"));

    click("Delete all data");
    click("Confirm delete");
    ASSERT_EQ(view_.screen(), "profiles");
    EXPECT_TRUE(view_.profiles().isEmpty());
    EXPECT_NE(button("Create profile"), nullptr);
    EXPECT_EQ(button("Cancel"), nullptr);  // There is nowhere to go back to
}

TEST_F(QtUiTest, StartupErrorWindowShowsTheReason) {
    engine_.setInitialProperties({{"message", "No <key>"}});
    engine_.load(QUrl("qrc:/LittleTales/StartupError.qml"));
    window_ = qobject_cast<QQuickWindow*>(engine_.rootObjects().last());
    ASSERT_NE(window_, nullptr);
    settle();
    EXPECT_TRUE(shows("No <key>"));
}

TEST_F(QtUiTest, TheProfileFormsButtonsDoNotOverlap) {
    settle();
    click("Story time with " + view_.childName());
    click("New profile");
    const auto rect = [this](const QString& label) {
        QQuickItem* item = button(label);
        return item->mapRectToScene(item->boundingRect());
    };
    EXPECT_LE(rect("she").bottom(), rect("English").top());
}

TEST_F(QtUiTest, TheStoryMenuTakesARatingAndFitsAShortWindow) {
    view_.showHome({"Asha", {},
                    {{1, "A story", "magical_forest", "2026-12-21T10:00:00Z", false, true, 0, "",
                      "ok"}}, {}, 4});
    settle();
    resize(480, 400);
    click("More options for A story");
    QElapsedTimer opening;
    opening.start();
    while (opening.elapsed() < 300) QCoreApplication::processEvents();
    for (const char* label : {"Info", "Loved it", "It was OK", "Not really", "Delete story"}) {
        EXPECT_TRUE(insideWindow(label)) << label;
    }
}

TEST_F(QtUiTest, AStoryCanBeRatedAtItsEndOrNot) {
    settle();
    click("Make your first story");
    click(view_.themes().first().toMap().value("name").toString());
    click("Next page");
    click("Next page");
    click(view_.choices().first().toMap().value("label").toString());
    click("Continue story");
    click("Next page");
    click("Next page");
    ASSERT_EQ(view_.screen(), "end");
    EXPECT_EQ(view_.rating(), "");

    const auto marked = [this](const char* label) {
        return !button(label)->property("quiet").toBool();
    };
    for (const char* label : {"Loved it", "It was OK", "Not really"}) {
        click(label);
        EXPECT_TRUE(marked(label)) << label;
    }
    EXPECT_FALSE(marked("Loved it"));
    EXPECT_EQ(view_.rating(), "no");

    // Side by side and centred, however narrow the window
    const auto place = [this](const char* label) {
        const QQuickItem* item = button(label);
        return item->mapRectToScene(item->boundingRect());
    };
    for (const int width : {1100, 480, 360}) {
        resize(width, 400);
        settle();
        const QRectF first = place("Loved it");
        const QRectF last = place("Not really");
        EXPECT_GE(first.left(), 0) << width;
        EXPECT_NEAR(first.left(), width - last.right(), 2) << width;
        EXPECT_NEAR(first.top(), last.top(), 1) << width;
        EXPECT_NEAR(first.height(), last.height(), 1) << width;
        EXPECT_LE(first.right(), place("It was OK").left()) << width;
    }
    press(Qt::Key_Return);  // Home still has the focus
    ASSERT_EQ(view_.screen(), "home");
    EXPECT_EQ(view_.library().first().toMap().value("rating").toString(), "no");
    view_.rateStory(view_.library().first().toMap().value("id").toLongLong(), "loved");
    settle();
    EXPECT_EQ(view_.library().first().toMap().value("rating").toString(), "loved");
}

TEST_F(QtUiTest, AnIdeaCanBeWrittenOrPassedOver) {
    const auto card = [](const char* text) {
        HomeScreen screen{"Asha", {{"magical_forest", "Magical Garden"}},
                          {{1, "A story", "magical_forest", "2026-12-21T10:00:00Z"}}, {}, 4};
        screen.suggestion = SuggestionCard{"magical_forest", text};
        return screen;
    };
    view_.showHome(card("Magical Garden: a tortoise who wants to share something"));
    settle();
    EXPECT_TRUE(shows("An idea for tonight"));
    for (const auto& size : {QSize(1100, 720), QSize(480, 400)}) {
        resize(size.width(), size.height());
        settle();
        for (const char* label : {"Write this", "Something else"}) {
            const QQuickItem* item = button(label);
            ASSERT_NE(item, nullptr) << label;
            const QRectF rect = item->mapRectToScene(item->boundingRect());
            EXPECT_GE(rect.left(), 0) << label;
            EXPECT_LE(rect.right(), size.width()) << label;
        }
    }
    view_.showHome({"Asha", {}, {}, {}, 4});
    settle();
    EXPECT_FALSE(shows("An idea for tonight"));
}

TEST_F(QtUiTest, AFinishedStoryBringsAnIdeaThatCanBeWritten) {
    settle();
    click("Make your first story");
    click(view_.themes().first().toMap().value("name").toString());
    click("Next page");
    click("Next page");
    click(view_.choices().first().toMap().value("label").toString());
    click("Continue story");
    click("Next page");
    click("Next page");
    click("Home");
    const QString first = view_.suggestion().value("text").toString();
    ASSERT_FALSE(first.isEmpty());
    EXPECT_TRUE(shows(first));
    click("Something else");
    EXPECT_NE(view_.suggestion().value("text").toString(), first);
    click("Write this");
    EXPECT_EQ(view_.screen(), "page");
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");  // No display needed
    qputenv("QT_QUICK_BACKEND", "software");
    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle("Basic");
    useAppFont();
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
