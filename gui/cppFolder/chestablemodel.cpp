#include "chestablemodel.h"

#include <QColor>
#include <QFont>

#include <type_traits>
#include <utility>

namespace {

template <typename Enum>
constexpr auto toUnderlyingValue(Enum e) noexcept
{
#if __cplusplus >= 202302L
    return std::to_underlying(e);
#else
    return static_cast<std::underlying_type_t<Enum>>(e);
#endif
}

} // namespace

ChessTableModel::ChessTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int ChessTableModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }
    return _rows.size();
}

int ChessTableModel::columnCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }
    return _headers.size();
}

QVariant ChessTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= _rows.size()) {
        return {};
    }

    const Row &r = _rows.at(index.row());
    const int col = index.column();
    if (col < 0 || col >= r.text.size()) {
        return {};
    }

    const bool cellMuted = r.muted || (col < r.mutedColumns.size() && r.mutedColumns.at(col));

    if (role == Qt::DisplayRole) {
        return r.text.at(col);
    }

    if (role == static_cast<int>(toUnderlyingValue(Roles::SortRole))) {
        if (col < r.values.size()) {
            return r.values.at(col);
        }
        return r.text.at(col);
    }

    if (role == Qt::TextAlignmentRole) {
        if (col == 1) {
            return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
        }
        return static_cast<int>(Qt::AlignCenter);
    }

    if (role == Qt::ForegroundRole && cellMuted) {
        return QColor(QStringLiteral("#8e8a9c"));
    }

    if (role == Qt::FontRole && cellMuted) {
        QFont f;
        f.setItalic(true);
        return f;
    }

    return {};
}

QVariant ChessTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || section < 0 || section >= _headers.size()) {
        return {};
    }

    if (role == Qt::DisplayRole) {
        return _headers.at(section);
    }

    if (role == Qt::TextAlignmentRole) {
        return static_cast<int>(Qt::AlignCenter);
    }

    return {};
}

void ChessTableModel::resetRows(const QStringList &headers, const QVector<Row> &rows)
{
    beginResetModel();
    _headers = headers;
    _rows = rows;
    endResetModel();
}

int ChessTableModel::idAt(int row) const
{
    if (row < 0 || row >= _rows.size()) {
        return -1;
    }
    return _rows.at(row).id;
}

#ifndef __INTELLISENSE__
#include "moc_chestablemodel.cpp"
#endif