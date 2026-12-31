#pragma once

#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantMap>

#include "avatar/avatar_service.h"

namespace littletales {

// The bridge between QML and the avatar feature. QML knows it as `Avatar`.
class QtAvatarView : public QObject {
    Q_OBJECT
    // Counts changes. A binding that reads it is worked out again after each.
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    // "missing", "downloading", "ready" or "failed"
    Q_PROPERTY(QString modelState READ modelState NOTIFY changed)

public:
    // The service must outlive this; this becomes its listener
    explicit QtAvatarView(avatar::AvatarService& service);

    int revision() const { return revision_; }
    QString modelState() const;

    // {state, hasPhoto, photo, chosen, picture, frame, suggestions, error}.
    // `frame` is {x, y, zoom}, as avatar::Frame, and `file` the stored photo. `state` is "none",
    // "saved", "generating", "suggested", "chosen" or "declined". Pictures are
    // image addresses, empty if there is none. `picture` is the one to show for
    // the child, cut to a circle: the chosen avatar, or else the photo. A
    // suggestion is {style, label, picture}, its picture also a circle.
    Q_INVOKABLE QVariantMap info(qlonglong childId) const;
    // A picked file cut to a circle, to show before it is kept
    Q_INVOKABLE QString preview(const QUrl& file, double x = 0.5, double y = 0.5,
                                double zoom = 1) const;
    // The reason it failed, or empty
    Q_INVOKABLE QString setPhoto(qlonglong childId, const QUrl& file, double x = 0.5,
                                 double y = 0.5, double zoom = 1);
    Q_INVOKABLE void setFrame(qlonglong childId, double x, double y, double zoom) {
        service_.setFrame(childId, {x, y, zoom});
    }
    Q_INVOKABLE void removePhoto(qlonglong childId) { service_.removePhoto(childId); }
    Q_INVOKABLE void tryAvatar(qlonglong childId) { service_.tryAvatar(childId); }
    Q_INVOKABLE void choose(qlonglong childId, const QString& style) {
        service_.choose(childId, style.toStdString());
    }
    Q_INVOKABLE void decline(qlonglong childId) { service_.decline(childId); }
    Q_INVOKABLE void downloadModels() { service_.downloadModels(); }

signals:
    void changed();

private:
    QString address(qlonglong childId, const QString& kind) const;
    QString roundAddress(qlonglong childId, const QString& kind) const;

    avatar::AvatarService& service_;
    int revision_ = 0;
};

}  // namespace littletales
