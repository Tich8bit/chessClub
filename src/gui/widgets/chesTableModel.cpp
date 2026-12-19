#include "chesTableModel.h"

#include <QColor>
#include <QFont>
#include <type_traits>
#include <utility>

namespace {

template <typename Enum>
constexpr auto toUnderlying(Enum value) noexcept
{
#if defined(__cpp_lib_to_underlying) && __cpp_lib_to_underlying >= 202102L
    return std::to_underlying(value);
#else
    return static_cast<std::underlying_type_t<Enum>>(value);
#endif
}

QVariant roleDisplayData(const ChessTableModel::Row &row, int col)
{
    return row.text.at(col);
}

QVariant roleDecorationData(const ChessTableModel::Row &row, int col)
{
    if (col < row.icons.size() && !row.icons.at(col).isNull()) {
        return row.icons.at(col);
    }
    return {};
}

QVariant roleSortData(const ChessTableModel::Row &row, int col)
{
    if (col < row.values.size()) {
        return row.values.at(col);
    }
    return row.text.at(col);
}

QVariant roleAlignmentData(int col)
{
    if (col == 1) {
        return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
    }
    return static_cast<int>(Qt::AlignCenter);
}

QVariant roleForegroundData(const ChessTableModel::Row &row, int col, bool cellMuted)
{
    if (col < row.foregrounds.size() && row.foregrounds.at(col).isValid()) {
        return row.foregrounds.at(col);
    }
    if (cellMuted) {
        return QColor(QStringLiteral("#8e8a9c"));
    }
    return {};
}

QVariant roleBackgroundData(const ChessTableModel::Row &row, int col)
{
    if (col < row.backgrounds.size() && row.backgrounds.at(col).isValid()) {
        return row.backgrounds.at(col);
    }
    return {};
}

QVariant roleFontData(const ChessTableModel::Row &row, int col, bool cellMuted)
{
    QFont font;
    if (cellMuted) {
        font.setItalic(true);
    }
    if (col < row.foregrounds.size() && row.foregrounds.at(col).isValid()) {
        font.setBold(true);
    }
    if (font.italic() || font.bold()) {
        return font;
    }
    return {};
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

    const Row &row = _rows.at(index.row());
    const int col = index.column();
    if (col < 0 || col >= row.text.size()) {
        return {};
    }

    const bool cellMuted = row.muted || (col < row.mutedColumns.size() && row.mutedColumns.at(col));

    if (role == Qt::DisplayRole) {
        return roleDisplayData(row, col);
    }
    if (role == Qt::DecorationRole) {
        return roleDecorationData(row, col);
    }
    if (role == toUnderlying(Roles::SortRole)) {
        return roleSortData(row, col);
    }
    if (role == Qt::TextAlignmentRole) {
        return roleAlignmentData(col);
    }
    if (role == Qt::ForegroundRole) {
        return roleForegroundData(row, col, cellMuted);
    }
    if (role == Qt::BackgroundRole) {
        return roleBackgroundData(row, col);
    }
    if (role == Qt::FontRole) {
        return roleFontData(row, col, cellMuted);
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

    if (role == Qt::DecorationRole) {
        if (section < _headerIcons.size() && !_headerIcons.at(section).isNull()) {
            return _headerIcons.at(section);
        }
        return {};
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

void ChessTableModel::setHorizontalHeaderIcons(const QVector<QIcon> &icons)
{
    _headerIcons = icons;
    if (!_headers.isEmpty()) {
        emit headerDataChanged(Qt::Horizontal, 0, _headers.size() - 1);
    }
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
