#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QSettings>
#include <QUrl>
#include <QtQml>
#include <QtQml/qqmlextensionplugin.h>

#include <exception>
#include <iostream>
#include <memory>

#include "app/app_context.h"
#include "avatar_feature.h"
#ifdef LITTLETALES_NARRATION
#include "narration/narration_feature.h"
#endif
#include "qt_story_view.h"
#include "qt_task_runner.h"
#include "ui/story_presenter.h"

// The pages are in a static library, so ask for them by name
Q_IMPORT_QML_PLUGIN(LittleTalesPlugin)

using namespace littletales;

namespace {

// A window with the reason, for when there is no terminal to read it in
void showStartupError(QGuiApplication& app, const QString& message) {
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"message", message}});
    engine.load(QUrl("qrc:/LittleTales/StartupError.qml"));
    if (!engine.rootObjects().isEmpty()) {
        app.exec();
    }
}

}  // namespace

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationVersion(LITTLETALES_VERSION);
    // The same look everywhere; this style allows custom buttons
    QQuickStyle::setStyle("Basic");
    useAppFont();

    const auto log = [](const std::string& line) { std::cerr << line << "\n"; };
    std::unique_ptr<AppContext> context;
    AppOptions options;
    try {
        options = optionsFromEnvironment(app.arguments().contains("--dummy"));
        options.seed_profile = false;  // The parent makes the profiles here
        context = std::make_unique<AppContext>(options, log);
    } catch (const std::exception& e) {
        log(e.what());
        if (!app.arguments().contains("--check")) {
            showStartupError(app, QString::fromUtf8(e.what()));
        }
        return 1;
    }

    // Destroyed in reverse order: the QML engine first, then what it uses
    const auto avatars = AvatarFeature::standard(
        avatarFolderFor(options.db_path),
        // Never with the mock, which is for trying the app out without the network
        !options.use_dummy);
#ifdef LITTLETALES_NARRATION
    // Null if its config cannot be used: the app then works without it
    std::string narrationError;
    const auto narration = NarrationFeature::standard(
        narrationFolderFor(options.db_path), options.root_dir, context->repository(),
        !options.use_dummy, narrationError);
    if (!narration) log("[Narration off] " + narrationError);
#endif
    QtTaskRunner runner;
    QtStoryView view;
    PresenterOptions presenting{context->recommender()};
    presenting.profileDeleted = [&](std::int64_t id) {
        avatars->service().removePhoto(id);
#ifdef LITTLETALES_NARRATION
        if (narration) narration->service().removeChild(id);
#endif
    };
    presenting.dataDeleted = [&] {
        avatars->service().removeAll();
#ifdef LITTLETALES_NARRATION
        if (narration) narration->service().removeAll();
#endif
    };
#ifdef LITTLETALES_NARRATION
    presenting.storyDeleted = [&](std::int64_t id) {
        if (narration) narration->service().removeStory(id);
    };
#endif
    StoryPresenter presenter(context->manager(), context->repository(), context->config(),
                             ChildProfile{}, view, runner, log,  // Asks who first
                             StoryPresenter::kTimeLimit, presenting);
    view.setActions(&presenter);
    // Text size and bedtime colours are kept from one visit to the next
    QSettings settings("LittleTales", "LittleTales");
    view.setNight(settings.value("night", view.night()).toBool());
    view.setStorySize(settings.value("storySize", view.storySize()).toInt());
    QObject::connect(&view, &QtStoryView::preferencesChanged, [&] {
        settings.setValue("night", view.night());
        settings.setValue("storySize", view.storySize());
    });
    presenter.start();

    // In QML: `import LittleTales.Backend`, then `Story.screen`, `Story.next()`
    qmlRegisterSingletonInstance("LittleTales.Backend", 1, 0, "Story", &view);
    qmlRegisterSingletonInstance("LittleTales.Backend", 1, 0, "Avatar", &avatars->view());
    QQmlApplicationEngine engine;
#ifdef LITTLETALES_NARRATION
    if (narration) narration->addTo(engine);
#endif
    engine.addImageProvider("avatar", avatars->makeImageProvider());
    engine.load(QUrl("qrc:/LittleTales/Main.qml"));
    if (engine.rootObjects().isEmpty()) {
        return 1;  // Qt has already printed why
    }

    // Only a list that was read is trusted: an empty one removes every picture
    const auto profiles = context->repository().listChildProfiles();
    if (profiles.ok) {
        std::vector<std::int64_t> ids;
        for (const auto& profile : profiles.value) ids.push_back(profile.id);
        avatars->service().reconcile(ids);
    }

#ifdef LITTLETALES_NARRATION
    if (narration) narration->reconcile(context->repository());  // Goes on with what waited
#endif

    // For the build's test: the window loaded, so stop here
    if (app.arguments().contains("--check")) {
        return 0;
    }
    avatars->service().downloadModels();  // In the background
    const int result = app.exec();  // The event loop; returns when the window closes
    presenter.cancel();             // Do not wait for a story nobody will read
    runner.finish();                // Lets the presenter drop a half-made story
    return result;
}
