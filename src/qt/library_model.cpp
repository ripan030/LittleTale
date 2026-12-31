#include "library_model.h"

#include <QHash>
#include <QVariantMap>

#include <algorithm>

namespace littletales {

namespace {

constexpr int kEntryRole = Qt::UserRole;

qlonglong idOf(const QVariant& story) {
    return story.toMap().value("id").toLongLong();
}

}  // namespace

void LibraryModel::update(const QVariantList& stories) {
    QHash<qlonglong, int> places;  // Where each story is to be
    for (int row = 0; row < stories.size(); ++row) places.insert(idOf(stories[row]), row);

    for (int row = static_cast<int>(stories_.size()) - 1; row >= 0; --row) {
        if (!places.contains(idOf(stories_[row]))) remove(row);
    }

    for (int row = 0; row < stories.size(); ++row) {
        const auto holds = [&](int at) {
            return at < stories_.size() && idOf(stories_[at]) == idOf(stories[row]);
        };
        if (!holds(row) && holds(row + 1)) {
            // The story here goes further down: one move, rather than one for
            // every story it passes
            move(row, std::min(places.value(idOf(stories_[row])),
                               static_cast<int>(stories_.size()) - 1));
        } else if (!holds(row)) {
            int from = row + 1;
            while (from < stories_.size() && !holds(from)) ++from;
            if (from < stories_.size()) move(from, row);
            else insert(row, stories[row]);
        }
        if (stories_[row] != stories[row]) {
            stories_[row] = stories[row];
            emit dataChanged(index(row), index(row));
        }
    }
}

int LibraryModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(stories_.size());
}

QVariant LibraryModel::data(const QModelIndex& index, int role) const {
    return index.isValid() && index.row() < stories_.size() && role == kEntryRole
               ? stories_[index.row()]
               : QVariant{};
}

QHash<int, QByteArray> LibraryModel::roleNames() const {
    return {{kEntryRole, "entry"}};
}

void LibraryModel::remove(int row) {
    beginRemoveRows({}, row, row);
    stories_.removeAt(row);
    endRemoveRows();
}

void LibraryModel::insert(int row, const QVariant& story) {
    beginInsertRows({}, row, row);
    stories_.insert(row, story);
    endInsertRows();
}

void LibraryModel::move(int from, int to) {
    // Qt wants the row it goes in front of, counted before the move
    beginMoveRows({}, from, from, {}, to > from ? to + 1 : to);
    stories_.move(from, to);
    endMoveRows();
}

}  // namespace littletales
