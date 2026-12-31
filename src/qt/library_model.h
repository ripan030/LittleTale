#pragma once

#include <QAbstractListModel>
#include <QVariantList>

namespace littletales {

// The stories on Home. When the list changes, it tells QML which rows moved or
// changed, so that marking one story does not rebuild the tile of every other.
class LibraryModel : public QAbstractListModel {
    Q_OBJECT

public:
    using QAbstractListModel::QAbstractListModel;

    // Maps as QtStoryView describes them, each with its own `id`
    void update(const QVariantList& stories);
    const QVariantList& stories() const { return stories_; }

    int rowCount(const QModelIndex& parent = {}) const override;
    // The one role, `entry`, is the whole map
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    void remove(int row);
    void insert(int row, const QVariant& story);
    void move(int from, int to);

    QVariantList stories_;
};

}  // namespace littletales
