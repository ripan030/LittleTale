#include <gtest/gtest.h>

#include <QGuiApplication>
#include <QImage>
#include <QQuickStyle>

#include <filesystem>
#include <memory>

#include "app/app_context.h"
#include "avatar_feature.h"
#include "fakes.h"
#include "mock_app.h"
#include "qt_story_view.h"
#include "ui/story_presenter.h"

using namespace littletales;
using namespace littletales::avatar;
namespace fs = std::filesystem;

namespace {

class QtAvatarTest : public ::testing::Test {
protected:
    QtAvatarTest() {
        std::vector<std::unique_ptr<IAvatarStyle>> styles;
        styles.push_back(std::make_unique<FakeStyle>("anime"));
        auto downloader = std::make_unique<FakeDownloader>();
        downloader->present = {"anime.onnx"};
        feature = std::make_unique<AvatarFeature>(dir.file("avatar"), std::move(styles),
                                                  std::move(downloader));
        QImage image(20, 10, QImage::Format_RGB32);
        image.fill(Qt::red);
        image.save(QString::fromStdString(dir.file("in.png")));
    }

    QtAvatarView& view() { return feature->view(); }
    QUrl photo() { return QUrl::fromLocalFile(QString::fromStdString(dir.file("in.png"))); }
    QImage load(const QString& address) {
        const std::unique_ptr<QQuickImageProvider> provider(feature->makeImageProvider());
        QSize size;
        return provider->requestImage(address.mid(QString("image://avatar/").size()), &size, {});
    }

    TempDir dir;
    std::unique_ptr<AvatarFeature> feature;
};

TEST_F(QtAvatarTest, TellsQmlWhereAChildStands) {
    EXPECT_EQ(view().info(1).value("state"), "none");
    const int before = view().revision();
    EXPECT_EQ(view().setPhoto(1, photo()), "");
    feature->finishWork();
    EXPECT_GT(view().revision(), before);

    const QVariantMap info = view().info(1);
    EXPECT_EQ(info.value("state"), "suggested");
    EXPECT_EQ(info.value("suggestions").toList().size(), 1);
    EXPECT_EQ(load(info.value("photo").toString()).size(), QSize(20, 10));

    view().choose(1, "anime");
    EXPECT_EQ(view().info(1).value("state"), "chosen");
    EXPECT_FALSE(load(view().info(1).value("picture").toString()).isNull());
    EXPECT_FALSE(view().info(1).value("chosen").toString().isEmpty());
}

TEST_F(QtAvatarTest, APictureCanBeAskedForByWidthAlone) {
    view().setPhoto(1, photo());
    const std::unique_ptr<QQuickImageProvider> provider(feature->makeImageProvider());
    QSize size;
    for (const QSize asked : {QSize(10, 0), QSize(10, -1), QSize(0, 5)}) {
        EXPECT_EQ(provider->requestImage("1/photo", &size, asked).size(), QSize(10, 5));
    }
}

TEST_F(QtAvatarTest, ARoundPictureIsSeeThroughAtItsCorners) {
    view().setPhoto(1, photo());
    const QImage round = load("image://avatar/round/1/photo");
    ASSERT_EQ(round.size(), QSize(10, 10));
    EXPECT_EQ(qAlpha(round.pixel(0, 0)), 0);
    EXPECT_EQ(qAlpha(round.pixel(5, 5)), 255);
}

TEST_F(QtAvatarTest, TheChildsPictureIsTheAvatarOrElseThePhoto) {
    const auto picture = [this] { return view().info(1).value("picture").toString(); };
    EXPECT_EQ(picture(), "");
    view().setPhoto(1, photo());
    feature->finishWork();
    EXPECT_TRUE(picture().startsWith("image://avatar/round/1/photo?"));
    view().choose(1, "anime");
    EXPECT_TRUE(picture().startsWith("image://avatar/round/1/anime?"));
    view().decline(1);
    EXPECT_TRUE(picture().startsWith("image://avatar/round/1/photo?"));
    EXPECT_FALSE(view().info(1).value("photo").toString().isEmpty());
    view().removePhoto(1);
    EXPECT_EQ(picture(), "");
}

TEST_F(QtAvatarTest, APickedFileIsShownRoundAndLeftAsItIs) {
    const std::string before = fileSha256(dir.file("in.png"));
    const std::unique_ptr<QQuickImageProvider> provider(feature->makeImageProvider());
    const QString id = view().preview(photo()).mid(QString("image://avatar/").size());
    QSize size;
    const QImage round = provider->requestImage(id, &size, QSize(30, 0));
    // A circle as wide as asked for, though the picture is twice as wide as tall
    ASSERT_EQ(round.size(), QSize(30, 30));
    EXPECT_EQ(qAlpha(round.pixel(0, 0)), 0);
    EXPECT_EQ(fileSha256(dir.file("in.png")), before);
    EXPECT_EQ(view().preview(QUrl("https://example.invalid/a.png")), "");
}

TEST_F(QtAvatarTest, AnOddImageAddressGivesNothing) {
    view().setPhoto(1, photo());
    for (const char* id : {"1/../../in", "x/photo", "2/photo", "1/none"}) {
        EXPECT_TRUE(load(QString("image://avatar/") + id).isNull()) << id;
    }
}

TEST_F(QtAvatarTest, OnlyALocalFileCanBeAPhoto) {
    EXPECT_FALSE(view().setPhoto(1, QUrl("https://example.invalid/a.png")).isEmpty());
    EXPECT_EQ(view().info(1).value("state"), "none");
}

TEST_F(QtAvatarTest, DeletingProfilesAndDataRemovesThePictures) {
    AppContext app(mockOptions());
    QtStoryView story;
    InlineRunner runner;
    PresenterOptions options;
    options.profileDeleted = [this](std::int64_t id) { feature->service().removePhoto(id); };
    options.dataDeleted = [this] { feature->service().removeAll(); };
    StoryPresenter presenter(app.manager(), app.repository(), app.config(), app.child(), story,
                             runner, {}, StoryPresenter::kTimeLimit, options);
    presenter.start();
    EXPECT_EQ(story.childId(), app.child().id);

    const qlonglong child = app.child().id;
    view().setPhoto(child, photo());
    view().setPhoto(99, photo());
    feature->finishWork();
    presenter.deleteProfile(child);
    EXPECT_EQ(view().info(child).value("state"), "none");
    EXPECT_EQ(view().info(99).value("state"), "suggested");
    presenter.deleteAllData();
    EXPECT_EQ(view().info(99).value("state"), "none");
}

TEST(AvatarFolderTest, IsBesideTheStoryDatabaseOrTemporary) {
    EXPECT_EQ(avatarFolderFor("/a/b/littletales.db"), "/a/b/avatar");
    EXPECT_EQ(avatarFolderFor("library.db"), "./avatar");
    EXPECT_EQ(avatarFolderFor(""), "");
}

TEST(AvatarHashTest, IsTheFilesSha256) {
    TempDir dir;
    std::ofstream(dir.file("a")) << "abc";
    EXPECT_EQ(fileSha256(dir.file("a")),
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    EXPECT_EQ(fileSha256(dir.file("none")), "");
}

TEST_F(QtAvatarTest, ARoundPictureIsOfTheFramedSquare) {
    // Red on the left, blue on the right
    QImage halves(20, 10, QImage::Format_RGB32);
    halves.fill(Qt::red);
    for (int x = 10; x < 20; ++x) {
        for (int y = 0; y < 10; ++y) halves.setPixelColor(x, y, Qt::blue);
    }
    ASSERT_TRUE(halves.save(QString::fromStdString(dir.file("in.png"))));
    view().setPhoto(1, photo());
    const auto middle = [this](const QString& address) {
        return load(address).pixelColor(5, 5);
    };
    view().setFrame(1, 0, 0.5, 1);
    EXPECT_EQ(middle("image://avatar/round/1/photo"), QColor(Qt::red));
    view().setFrame(1, 1, 0.5, 1);
    EXPECT_EQ(middle("image://avatar/round/1/photo"), QColor(Qt::blue));
    EXPECT_EQ(middle(view().preview(photo(), 1, 0.5, 1)), QColor(Qt::blue));
    EXPECT_EQ(load("image://avatar/1/photo").size(), QSize(20, 10));  // Still whole
}

}  // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QUICK_BACKEND", "software");
    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle("Basic");
    useAppFont();
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
