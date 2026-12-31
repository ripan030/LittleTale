#include <QtQml/qqmlextensionplugin.h>

#include "ui_harness.h"

Q_IMPORT_QML_PLUGIN(LittleTalesPlugin)

using namespace littletales;

namespace {

TEST_F(AvatarUiTest, APhotoIsAddedAndDeletedInSettings) {
    click("Settings");
    ASSERT_NE(button("Add photo " + childName()), nullptr);
    pickPhoto("photoControls " + childName());
    EXPECT_EQ(state(child()), "suggested");
    click("Not now");
    EXPECT_NE(button("Change photo " + childName()), nullptr);
    screenshot("settings-photo");
    click("Delete photo " + childName());
    EXPECT_EQ(state(child()), "none");
    EXPECT_NE(button("Add photo " + childName()), nullptr);
}

TEST_F(AvatarUiTest, APhotoPickedInTheFormIsKeptOnlyOnSaving) {
    click("Settings");
    click("Edit " + childName());
    pickPhoto("photoControls");
    click("Cancel");
    EXPECT_EQ(state(child()), "none");

    click("Edit " + childName());
    pickPhoto("photoControls");
    screenshot("profile-form");
    click("Save");
    EXPECT_EQ(state(child()), "suggested");
    click("Not now");

    click("Edit " + childName());
    click("Delete photo");
    EXPECT_EQ(state(child()), "declined");  // Not until it is saved
    click("Save");
    EXPECT_EQ(state(child()), "none");
}

TEST_F(AvatarUiTest, ANewProfileGetsItsPhoto) {
    click("Settings");
    click("Add profile");
    pickPhoto("photoControls");
    QQuickItem* name = named("nameField");
    ASSERT_NE(name, nullptr);
    name->setProperty("text", "Asha");
    click("Create profile");

    ASSERT_EQ(view_.profiles().size(), 2);
    const qlonglong added = view_.profiles().last().toMap().value("id").toLongLong();
    EXPECT_EQ(state(added), "suggested");
    EXPECT_EQ(state(child()), "none");
    EXPECT_EQ(offered(), "anime");
}

TEST_F(AvatarUiTest, AnAvatarIsOfferedAndCanBeUsedOrDropped) {
    EXPECT_EQ(named("avatarSuggestion"), nullptr);
    avatars_->view().setPhoto(child(), photo());
    settle();
    ASSERT_NE(named("avatarSuggestion"), nullptr);
    screenshot("suggestion");
    press(Qt::Key_Return);
    EXPECT_EQ(state(child()), "chosen");
    EXPECT_EQ(named("avatarSuggestion"), nullptr);

    click("Settings");
    click("Use no avatar " + childName());
    EXPECT_EQ(state(child()), "declined");
    EXPECT_EQ(named("avatarSuggestion"), nullptr);
}

TEST_F(AvatarUiTest, NotNowIsKeptUntilTryAvatar) {
    avatars_->view().setPhoto(child(), photo());
    settle();
    click("Not now");
    EXPECT_EQ(named("avatarSuggestion"), nullptr);
    click("Settings");
    click("Try avatar " + childName());
    EXPECT_NE(named("avatarSuggestion"), nullptr);
}

TEST_F(AvatarUiTest, NothingIsOfferedOverAStory) {
    presenter_.startStory("magical_forest");
    settle();
    ASSERT_EQ(view_.screen(), "page");
    avatars_->view().setPhoto(child(), photo());
    settle();
    EXPECT_EQ(state(child()), "suggested");
    EXPECT_EQ(named("avatarSuggestion"), nullptr);
    presenter_.goHome();
    settle();
    EXPECT_NE(named("avatarSuggestion"), nullptr);
}

TEST_F(AvatarUiTest, TheStoryShowsTheAvatarOrElseThePhoto) {
    const auto source = [this](const QString& name) {
        QQuickItem* item = named(name);
        return item ? item->property("source").toUrl().toString() : QString("not shown");
    };
    presenter_.startStory("magical_forest");
    settle();
    EXPECT_EQ(source("avatarMedallion"), "");  // The figure
    EXPECT_NE(named("portraitFigure"), nullptr);
    EXPECT_EQ(named("avatarPortrait"), nullptr);

    avatars_->view().setPhoto(child(), photo());
    settle();
    EXPECT_TRUE(source("avatarMedallion").contains("/photo?"));
    EXPECT_EQ(named("portraitFigure"), nullptr);
    avatars_->view().choose(child(), "anime");
    settle();
    EXPECT_TRUE(source("avatarMedallion").contains("/anime?"));
    screenshot("chapter-wide");

    resize(600, 700);
    EXPECT_EQ(named("avatarMedallion"), nullptr);  // Hidden with the story picture
    EXPECT_TRUE(source("avatarPortrait").contains("/anime?"));
    screenshot("chapter-narrow");

    avatars_->view().decline(child());
    settle();
    EXPECT_TRUE(source("avatarPortrait").contains("/photo?"));
}

TEST_F(AvatarUiTest, TheProfileCardShowsTheChildsPicture) {
    presenter_.showProfiles();
    settle();
    const QString card = "profilePortrait " + childName();
    ASSERT_NE(named(card), nullptr);
    EXPECT_NE(named("portraitFigure"), nullptr);
    screenshot("profiles-figure");

    avatars_->view().setPhoto(child(), photo());
    settle();
    EXPECT_TRUE(named(card)->property("source").toUrl().toString().contains("/photo?"));
    EXPECT_EQ(named("portraitFigure"), nullptr);
    avatars_->view().choose(child(), "anime");
    settle();
    EXPECT_TRUE(named(card)->property("source").toUrl().toString().contains("/anime?"));
    screenshot("profiles-avatar");
}

TEST_F(AvatarUiTest, ThePictureIsAdjustedInSettingsAndCancelKeepsIt) {
    avatars_->view().setPhoto(child(), photo());
    settle();
    press(Qt::Key_Return);
    click("Settings");
    const auto frame = [this] {
        return avatars_->view().info(child()).value("frame").toMap();
    };
    const auto zoomIn = [this] {
        QQuickItem* slider = named("zoomSlider");
        ASSERT_NE(slider, nullptr);
        slider->setProperty("value", 2.0);
        ASSERT_TRUE(QMetaObject::invokeMethod(slider, "moved"));
    };

    click("Adjust " + childName());
    ASSERT_NE(named("framedPhoto"), nullptr);
    zoomIn();
    click("Cancel adjusting");
    EXPECT_EQ(frame().value("zoom").toDouble(), 1);

    click("Adjust " + childName());
    zoomIn();
    screenshot("adjust");
    resize(480, 400);
    screenshot("adjust-small");
    resize(1100, 720);
    click("Save framing");
    EXPECT_EQ(frame().value("zoom").toDouble(), 2);
    EXPECT_EQ(state(child()), "chosen");  // Made again, and still chosen
}

TEST_F(AvatarUiTest, TheFormKeepsAnAdjustmentOnlyOnSaving) {
    click("Settings");
    click("Edit " + childName());
    pickPhoto("photoControls");
    const auto zoomIn = [this] {
        click("Adjust");
        QQuickItem* slider = named("zoomSlider");
        ASSERT_NE(slider, nullptr);
        slider->setProperty("value", 2.0);
        ASSERT_TRUE(QMetaObject::invokeMethod(slider, "moved"));
        click("Save framing");
    };
    const auto zoom = [this] {
        return avatars_->view().info(child()).value("frame").toMap().value("zoom").toDouble();
    };
    zoomIn();
    EXPECT_EQ(state(child()), "none");  // Nothing kept yet
    click("Save");
    EXPECT_EQ(zoom(), 2);
    click("Not now");

    click("Edit " + childName());
    click("Adjust");
    click("Centre it");
    click("Save framing");
    EXPECT_EQ(zoom(), 2);
    click("Save");
    EXPECT_EQ(zoom(), 1);
}

class AvatarModelMissingTest : public AvatarUiTest {
protected:
    AvatarModelMissingTest() { modelPresent_ = false; }
};

TEST_F(AvatarModelMissingTest, SettingsShowsTheDownloadAndTriesAgain) {
    downloader_->fails = true;
    avatars_->service().downloadModels();
    settle();
    click("Settings");
    EXPECT_TRUE(shows("The avatar model could not be downloaded."));
    pickPhoto("photoControls " + childName());
    EXPECT_TRUE(shows("Waiting for the avatar model."));
    screenshot("model-missing");

    downloader_->fails = false;
    click("Retry download");
    settle();  // The download started a generation
    EXPECT_EQ(state(child()), "suggested");
    EXPECT_NE(named("avatarSuggestion"), nullptr);
}

class ThreeStyleTest : public AvatarUiTest {
protected:
    ThreeStyleTest() { styles_ = {"anime", "ghibli", "drawn"}; }

    void offer() {
        avatars_->view().setPhoto(child(), photo());
        settle();
        ASSERT_EQ(offered(), "anime");
    }
    QString chosen() { return avatars_->view().info(child()).value("chosen").toString(); }
};

TEST_F(ThreeStyleTest, TheArrowKeysGoRoundAndEnterTakesTheMiddleOne) {
    offer();
    screenshot("carousel");
    press(Qt::Key_Left);
    EXPECT_EQ(offered(), "drawn");
    press(Qt::Key_Right);
    press(Qt::Key_Right);
    EXPECT_EQ(offered(), "ghibli");
    resize(480, 720);
    screenshot("carousel-narrow");
    press(Qt::Key_Return);
    EXPECT_TRUE(chosen().contains("/ghibli?"));
}

TEST_F(ThreeStyleTest, ASwipeOrAClickAtTheSideBringsTheNextAndADoubleClickTakesIt) {
    offer();
    swipe(80, -80);  // Right to left
    EXPECT_EQ(offered(), "ghibli");
    swipe(-80, 80);
    EXPECT_EQ(offered(), "anime");
    swipe(20, -5);  // Too short to count
    EXPECT_EQ(offered(), "anime");

    const qreal side = named("avatarTrack")->width() / 2 - 20;
    swipe(side, side);
    EXPECT_EQ(offered(), "ghibli");
    EXPECT_EQ(state(child()), "suggested");

    mouse(QEvent::MouseButtonPress, 0);
    mouse(QEvent::MouseButtonRelease, 0);
    mouse(QEvent::MouseButtonPress, 0);
    mouse(QEvent::MouseButtonDblClick, 0);  // The sheet is gone after this
    EXPECT_TRUE(chosen().contains("/ghibli?"));
}

}  // namespace
