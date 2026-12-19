#pragma once

#include <QHeaderView>
#include <QIcon>
#include <QPainter>
#include <QRect>
#include <QSize>
#include <QString>
#include <QTableWidgetItem>
#include <QVector>
#include <QWidget>
#include <memory>
#include <string_view>
#include <utility>

class Match;
class Player;

namespace main_window_ui {

template <typename T, typename Parent, typename... Args>
T *makeOwned(Parent *parent, Args &&...args)
{
    auto ptr = std::make_unique<T>(std::forward<Args>(args)..., parent);
    return ptr.release();
}

template <typename T, typename... Args>
T *makeManaged(Args &&...args)
{
    auto ptr = std::make_unique<T>(std::forward<Args>(args)...);
    return ptr.release();
}

QTableWidgetItem *makeTableItem(const QString &text, Qt::Alignment alignment = Qt::AlignLeft | Qt::AlignVCenter);
QTableWidgetItem *makeCenteredTableItem(const QString &text);
QString toQString(std::string_view sv);
QString playerNameOrDash(const std::shared_ptr<Player> &player);
bool isMatchInPast(const Match &match);
void prepareSpinAndEditWidgets(const QWidget *root);
void applyBlueTheme();

QIcon winBadgeIcon();
QIcon drawBadgeIcon();
QIcon lossBadgeIcon();
void useCenteredHeaderIcons(QHeaderView *header, const QSize &iconSize = QSize(16, 16));
void paintCenteredHeaderSection(const QHeaderView *header, QPainter *painter, const QRect &rect, int logicalIndex);

template <typename TableLike>
void configureFixedTable(TableLike *table, const QVector<int> &widths)
{
    if (!table || !table->horizontalHeader()) {
        return;
    }
    auto *header = table->horizontalHeader();
    header->setStretchLastSection(false);
    header->setSectionsMovable(false);
    table->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    table->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    const int cols = (widths.size() < header->count()) ? widths.size() : header->count();
    for (int col = 0; col < cols; ++col) {
        if (header->visualIndex(col) < 0) {
            continue;
        }
        header->setSectionResizeMode(col, QHeaderView::Fixed);
        table->setColumnWidth(col, widths[col]);
    }
}

} // namespace main_window_ui
