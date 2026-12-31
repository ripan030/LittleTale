#include "avatar_feature.h"

#include <QCryptographicHash>
#include <QFile>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>

#include <filesystem>

#include "avatar/anime_style.h"
#include "avatar/curl_model_downloader.h"
#include "avatar/drawn_style.h"
#include "avatar/ghibli_style.h"
#include "avatar/jp_face_style.h"
#include "avatar/toon_style.h"

namespace littletales {

namespace {

// The middle of the picture, with everything outside a circle see-through
QImage circle(const QImage& picture) {
    const int side = std::min(picture.width(), picture.height());
    QImage round(side, side, QImage::Format_ARGB32_Premultiplied);
    round.fill(Qt::transparent);
    QPainter painter(&round);
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addEllipse(0, 0, side, side);
    painter.setClipPath(path);
    painter.drawImage(QPoint((side - picture.width()) / 2, (side - picture.height()) / 2), picture);
    return round;
}

class AvatarImages final : public QQuickImageProvider {
public:
    explicit AvatarImages(const avatar::IAvatarStore& store)
        : QQuickImageProvider(QQuickImageProvider::Image), store_(store) {}

    QImage requestImage(const QString& id, QSize* size, const QSize& requested) override {
        // A photo just picked in a form and not yet kept: its path, in Base64
        static const QRegularExpression picked(
            "^round/picked/([A-Za-z0-9_-]+)(?:\\?([0-9.e+-]+),([0-9.e+-]+),([0-9.e+-]+))?$");
        const auto file = picked.match(id);
        if (file.hasMatch()) {
            const QByteArray path = QByteArray::fromBase64(file.captured(1).toLatin1(),
                                                           QByteArray::Base64UrlEncoding);
            avatar::Frame frame;
            if (file.hasCaptured(2)) {
                frame = {file.captured(2).toDouble(), file.captured(3).toDouble(),
                         file.captured(4).toDouble()};
            }
            return load(QString::fromUtf8(path), true, frame, size, requested);
        }
        static const QRegularExpression form(
            "^(round/)?(\\d+)/([a-z0-9_-]+)(\\?\\d+)?$");
        const auto match = form.match(id);
        if (!match.hasMatch()) return {};
        const qlonglong child = match.captured(2).toLongLong();
        const std::string kind = match.captured(3).toStdString();

        // An avatar was already made from the frame
        const bool isPhoto = kind == "photo";
        return load(QString::fromStdString(isPhoto ? store_.photoPath(child)
                                                   : store_.avatarPath(child, kind)),
                    !match.captured(1).isEmpty(),
                    isPhoto ? store_.load(child).frame : avatar::Frame{}, size, requested);
    }

private:
    // Only what is returned is cut or scaled: the file is left as it is
    static QImage load(const QString& path, bool round, const avatar::Frame& frame, QSize* size,
                       const QSize& requested) {
        QImageReader reader(path);
        reader.setDecideFormatFromContent(true);
        reader.setAutoTransform(true);  // Turns a camera's photo upright
        QImage image = reader.read();
        if (size) *size = image.size();
        // QML may ask for a width or a height alone, leaving the other 0
        const int width = requested.width();
        const int height = requested.height();
        // A circle is of the framed square, taken before scaling
        if (!image.isNull() && round) {
            const avatar::Square square =
                avatar::squareOf(frame, image.width(), image.height());
            image = image.copy(square.left, square.top, square.side, square.side);
        }
        if (!image.isNull() && width > 0 && height > 0) {
            image = image.scaled(width, height, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        } else if (!image.isNull() && width > 0) {
            image = image.scaledToWidth(width, Qt::SmoothTransformation);
        } else if (!image.isNull() && height > 0) {
            image = image.scaledToHeight(height, Qt::SmoothTransformation);
        }
        // Cut after scaling, so that the edge stays smooth
        if (!image.isNull() && round) image = circle(image);
        return image;
    }

    const avatar::IAvatarStore& store_;
};

// For runs that must not use the network
class NoDownloader final : public avatar::IModelDownloader {
public:
    bool installed(const avatar::ModelSpec&, const std::string&) const override { return false; }
    bool download(const avatar::ModelSpec&, const std::string&, const std::atomic<bool>&,
                  std::string& error) override {
        error = "Downloading is off.";
        return false;
    }
};

}  // namespace

std::string fileSha256(const std::string& path) {
    QFile file(QString::fromStdString(path));
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file)) return {};
    return hash.result().toHex().toStdString();
}

std::string avatarFolderFor(const std::string& databasePath) {
    if (databasePath.empty() || databasePath == ":memory:") return {};
    const auto parent = std::filesystem::path(databasePath).parent_path();
    return (parent.empty() ? std::filesystem::path(".") : parent).string() + "/avatar";
}

AvatarFeature::AvatarFeature(const std::string& folder,
                             std::vector<std::unique_ptr<avatar::IAvatarStyle>> styles,
                             std::unique_ptr<avatar::IModelDownloader> downloader)
    : temporary_(folder.empty() ? std::make_unique<QTemporaryDir>() : nullptr),
      folder_(temporary_ ? temporary_->path().toStdString() : folder),
      store_(folder_),
      downloader_(std::move(downloader)),
      service_(std::make_unique<avatar::AvatarService>(store_, std::move(styles), *downloader_,
                                                       downloads_, generation_,
                                                       folder_ + "/models")),
      view_(std::make_unique<QtAvatarView>(*service_)) {}

AvatarFeature::~AvatarFeature() {
    service_->shutdown();
    finishWork();
}

void AvatarFeature::finishWork() {
    downloads_.finish();  // First: its result can start a generation
    generation_.finish();
}

std::unique_ptr<AvatarFeature> AvatarFeature::standard(const std::string& folder,
                                                       bool mayDownload) {
    std::vector<std::unique_ptr<avatar::IAvatarStyle>> styles;
    styles.push_back(std::make_unique<avatar::AnimeStyle>());
    styles.push_back(std::make_unique<avatar::GhibliStyle>());
    styles.push_back(std::make_unique<avatar::JpFaceStyle>());
    styles.push_back(std::make_unique<avatar::DrawnStyle>());
    styles.push_back(std::make_unique<avatar::ToonStyle>());
    std::unique_ptr<avatar::IModelDownloader> downloader;
    if (mayDownload) {
        downloader = std::make_unique<avatar::CurlModelDownloader>(fileSha256);
    } else {
        downloader = std::make_unique<NoDownloader>();
    }
    return std::make_unique<AvatarFeature>(folder, std::move(styles), std::move(downloader));
}

QQuickImageProvider* AvatarFeature::makeImageProvider() const {
    return new AvatarImages(store_);
}

}  // namespace littletales
