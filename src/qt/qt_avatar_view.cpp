#include "qt_avatar_view.h"

#include <QVariantList>

namespace littletales {

using avatar::AvatarState;
using avatar::ModelState;

namespace {

QString name(AvatarState state) {
    switch (state) {
        case AvatarState::NoPhoto: return "none";
        case AvatarState::PhotoSaved: return "saved";
        case AvatarState::Generating: return "generating";
        case AvatarState::Suggested: return "suggested";
        case AvatarState::Chosen: return "chosen";
        case AvatarState::Declined: return "declined";
    }
    return {};
}

}  // namespace

QtAvatarView::QtAvatarView(avatar::AvatarService& service) : service_(service) {
    service_.setListener([this] {
        ++revision_;
        emit changed();
    });
}

QString QtAvatarView::modelState() const {
    switch (service_.modelState()) {
        case ModelState::Missing: return "missing";
        case ModelState::Downloading: return "downloading";
        case ModelState::Ready: return "ready";
        case ModelState::Failed: return "failed";
    }
    return {};
}

// The revision makes an address new, so that QML loads the picture again
QString QtAvatarView::address(qlonglong childId, const QString& kind) const {
    return QString("image://avatar/%1/%2?%3").arg(childId).arg(kind).arg(revision_);
}

QString QtAvatarView::roundAddress(qlonglong childId, const QString& kind) const {
    return address(childId, kind).replace("image://avatar/", "image://avatar/round/");
}

QString QtAvatarView::preview(const QUrl& file, double x, double y, double zoom) const {
    if (!file.isLocalFile()) return {};
    const auto path = file.toLocalFile().toUtf8().toBase64(QByteArray::Base64UrlEncoding |
                                                           QByteArray::OmitTrailingEquals);
    return "image://avatar/round/picked/" + QString::fromLatin1(path) +
           QString("?%1,%2,%3").arg(x).arg(y).arg(zoom);
}

QVariantMap QtAvatarView::info(qlonglong childId) const {
    const avatar::AvatarStatus status = service_.status(childId);
    const bool hasPhoto = status.state != AvatarState::NoPhoto;
    QVariantList suggestions;
    for (const auto& suggestion : status.suggestions) {
        const QString style = QString::fromStdString(suggestion.id);
        suggestions.append(QVariantMap{{"style", style},
                                       {"label", QString::fromStdString(suggestion.label)},
                                       {"picture", roundAddress(childId, style)}});
    }
    const QString chosen = status.chosen.empty()
                               ? QString()
                               : address(childId, QString::fromStdString(status.chosen));
    QString picture;
    if (!status.chosen.empty()) {
        picture = roundAddress(childId, QString::fromStdString(status.chosen));
    } else if (hasPhoto) {
        picture = roundAddress(childId, "photo");
    }
    return {{"state", name(status.state)},
            {"hasPhoto", hasPhoto},
            {"photo", hasPhoto ? address(childId, "photo") : QString()},
            {"chosen", chosen},
            {"picture", picture},
            {"file", hasPhoto ? QUrl::fromLocalFile(QString::fromStdString(
                                    service_.photoPath(childId)))
                              : QUrl()},
            {"frame", QVariantMap{{"x", status.frame.x},
                                  {"y", status.frame.y},
                                  {"zoom", status.frame.zoom}}},
            {"suggestions", suggestions},
            {"error", QString::fromStdString(status.error)}};
}

QString QtAvatarView::setPhoto(qlonglong childId, const QUrl& file, double x, double y,
                               double zoom) {
    std::string error;
    if (!file.isLocalFile()) return "Choose a picture kept on this computer.";
    service_.setPhoto(childId, file.toLocalFile().toStdString(), error, {x, y, zoom});
    return QString::fromStdString(error);
}

}  // namespace littletales
