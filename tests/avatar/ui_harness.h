#pragma once

#include <gtest/gtest.h>

#include <QElapsedTimer>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QQmlApplicationEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtQml>

#include <memory>

#include "app/app_context.h"
#include "avatar_feature.h"
#include "fakes.h"
#include "mock_app.h"
#include "qt_story_view.h"
#include "qt_task_runner.h"
#include "ui/story_presenter.h"

namespace littletales {

// The real window over the mock story writer and a fake avatar style
class AvatarUiTest : public ::testing::Test {
protected:
    void SetUp() override {
        std::vector<std::unique_ptr<avatar::IAvatarStyle>> styles;
        for (const std::string& id : styles_) {
            styles.push_back(std::make_unique<avatar::FakeStyle>(id));
        }
        auto downloader = std::make_unique<avatar::FakeDownloader>();
        downloader_ = downloader.get();
        if (modelPresent_) {
            for (const std::string& id : styles_) downloader_->present.insert(id + ".onnx");
        }
        avatars_ = std::make_unique<AvatarFeature>(dir_.file("avatar"), std::move(styles),
                                                   std::move(downloader));
        QImage picture(64, 64, QImage::Format_RGB32);
        picture.fill(QColor("#7F77DD"));
        ASSERT_TRUE(picture.save(QString::fromStdString(dir_.file("in.png"))));

        view_.setActions(&presenter_);
        presenter_.start();
        qmlRegisterSingletonInstance("LittleTales.Backend", 1, 0, "Story", &view_);
        qmlRegisterSingletonInstance("LittleTales.Backend", 1, 0, "Avatar", &avatars_->view());
        engine_.addImageProvider("avatar", avatars_->makeImageProvider());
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
        runner_.waitForDone();
        EXPECT_TRUE(warnings_.isEmpty()) << warnings_.join("\n").toStdString();
    }

    static void collect(QQuickItem* item, QList<QQuickItem*>& found) {
        for (QQuickItem* child : item->childItems()) {
            if (!child->isVisible()) continue;
            found.append(child);
            collect(child, found);
        }
    }

    QList<QQuickItem*> items() {
        QList<QQuickItem*> found;
        collect(window_->contentItem(), found);
        return found;
    }

    QQuickItem* named(const QString& name) {
        for (QQuickItem* item : items()) {
            if (item->objectName() == name) return item;
        }
        return nullptr;
    }

    bool shows(const QString& text) {
        for (QQuickItem* item : items()) {
            if (item->property("text").toString().contains(text)) return true;
        }
        return false;
    }

    QQuickItem* button(const QString& label) {
        for (QQuickItem* item : items()) {
            if (item->property("down").isValid() &&
                (item->property("text").toString() == label || item->objectName() == label)) {
                return item;
            }
        }
        return nullptr;
    }

    void click(const QString& label) {
        QQuickItem* item = button(label);
        ASSERT_NE(item, nullptr) << "No button: " << label.toStdString();
        ASSERT_TRUE(item->isEnabled()) << label.toStdString();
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

    // The style in the middle of the choosing screen
    QString offered() {
        QQuickItem* item = named("avatarCarousel");
        return item ? item->property("chosen").toMap().value("style").toString() : QString();
    }

    // A mouse event on the avatar track, x pixels right of its middle
    void mouse(QEvent::Type type, qreal x) {
        QQuickItem* track = named("avatarTrack");
        ASSERT_NE(track, nullptr);
        const QPointF at = track->mapToScene(QPointF(track->width() / 2 + x, track->height() / 2));
        const Qt::MouseButtons held =
            type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type, at, at, Qt::LeftButton, held, Qt::NoModifier);
        QCoreApplication::sendEvent(window_, &event);
        settle();
    }

    void swipe(qreal from, qreal to) {
        mouse(QEvent::MouseButtonPress, from);
        mouse(QEvent::MouseMove, to);
        mouse(QEvent::MouseButtonRelease, to);
    }

    // As the file dialog would
    void pickPhoto(const QString& controls) {
        QQuickItem* item = named(controls);
        ASSERT_NE(item, nullptr) << controls.toStdString();
        ASSERT_TRUE(QMetaObject::invokeMethod(item, "picked", Q_ARG(QUrl, photo())));
        settle();
    }

    QUrl photo() { return QUrl::fromLocalFile(QString::fromStdString(dir_.file("in.png"))); }

    void settle() {
        runner_.waitForDone();
        avatars_->finishWork();
        QCoreApplication::processEvents();
    }

    void resize(int width, int height) {
        window_->resize(width, height);
        for (int i = 0; i < 5; ++i) QCoreApplication::processEvents();
    }

    // Set LITTLETALES_SCREENSHOTS to a folder to keep a picture
    void screenshot(const QString& name) {
        const QString folder = qEnvironmentVariable("LITTLETALES_SCREENSHOTS");
        if (folder.isEmpty()) return;
        QElapsedTimer fade;
        fade.start();
        while (fade.elapsed() < 400) QCoreApplication::processEvents();
        window_->grabWindow().save(folder + "/" + name + ".png");
    }

    QString state(qlonglong child) {
        return avatars_->view().info(child).value("state").toString();
    }
    qlonglong child() { return app_.child().id; }
    QString childName() { return QString::fromStdString(app_.child().name); }

    bool modelPresent_ = true;
    std::vector<std::string> styles_{"anime"};
    TempDir dir_;
    AppContext app_{mockOptions()};
    std::unique_ptr<AvatarFeature> avatars_;
    avatar::FakeDownloader* downloader_ = nullptr;
    QtTaskRunner runner_;
    QtStoryView view_;
    StoryPresenter presenter_{app_.manager(), app_.repository(), app_.config(),
                              app_.child(), view_, runner_};
    QStringList warnings_;
    QQmlApplicationEngine engine_;
    QQuickWindow* window_ = nullptr;
};

}  // namespace littletales
