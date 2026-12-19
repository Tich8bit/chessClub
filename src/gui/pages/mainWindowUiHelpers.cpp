#include "mainWindowUiHelpers.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QColor>
#include <QDate>
#include <QHeaderView>
#include <QIcon>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPen>
#include <QPixmap>
#include <QRect>
#include <QSize>
#include <QStyleOptionHeader>
#include <QTableView>
#include <QTime>
#include <chrono>
#include <ctime>
#include <string>

#include "match.h"
#include "player.h"
#include "scheduleValidator.h"

namespace {

QIcon makeBadgeIcon(const QColor &bgColor, int mode)
{
    constexpr int size = 16;
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);

    painter.setPen(Qt::NoPen);
    painter.setBrush(bgColor);
    painter.drawRoundedRect(0.5, 0.5, size - 1.0, size - 1.0, 4.0, 4.0);

    QPen pen(QColor(QStringLiteral("#ffffff")));
    pen.setWidthF(1.75);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    if (mode == 0) {
        QPainterPath check;
        check.moveTo(4.0, 8.3);
        check.lineTo(6.9, 11.2);
        check.lineTo(12.2, 5.0);
        painter.drawPath(check);
    } else if (mode == 1) {
        painter.drawLine(QPointF(4.2, 6.1), QPointF(11.8, 6.1));
        painter.drawLine(QPointF(4.2, 9.9), QPointF(11.8, 9.9));
    } else {
        painter.drawLine(QPointF(4.6, 4.6), QPointF(11.4, 11.4));
        painter.drawLine(QPointF(11.4, 4.6), QPointF(4.6, 11.4));
    }

    return QIcon(pixmap);
}

// Composition instead of subclassing QHeaderView keeps inheritance depth within Sonar's limit (<= 5).
class CenteredIconHeaderPainter final {
public:
    CenteredIconHeaderPainter(const QHeaderView *header, QSize iconSize)
        : _header(header)
        , _iconSize(iconSize)
    {
    }

    void paintSection(QPainter *painter, const QRect &rect, int logicalIndex) const
    {
        const auto *m = _header ? _header->model() : nullptr;
        if (!painter || !rect.isValid() || !m) {
            return;
        }
        if (logicalIndex < 0 || logicalIndex >= m->columnCount() || _header->visualIndex(logicalIndex) < 0) {
            return;
        }

        const QVariant deco = m->headerData(logicalIndex, _header->orientation(), Qt::DecorationRole);
        const QVariant textVal = m->headerData(logicalIndex, _header->orientation(), Qt::DisplayRole);
        const QString text = textVal.toString();
        const QIcon headerIcon = deco.canConvert<QIcon>() ? deco.value<QIcon>() : QIcon();

        if (headerIcon.isNull() || !text.isEmpty()) {
            return;
        }

        QStyleOptionHeader opt;
        opt.initFrom(_header);
        opt.rect = rect;
        opt.section = logicalIndex;
        opt.orientation = _header->orientation();
        opt.text.clear();
        opt.icon = QIcon();

        if (const int sortSection = _header->sortIndicatorSection();
            _header->isSortIndicatorShown() && sortSection == logicalIndex && _header->visualIndex(sortSection) >= 0) {
            opt.sortIndicator = (_header->sortIndicatorOrder() == Qt::AscendingOrder)
                ? QStyleOptionHeader::SortUp
                : QStyleOptionHeader::SortDown;
        }

        _header->style()->drawControl(QStyle::CE_Header, &opt, painter, _header);

        const int w = _iconSize.width();
        const int h = _iconSize.height();
        const QRect iconRect(
            rect.x() + (rect.width() - w) / 2,
            rect.y() + (rect.height() - h) / 2,
            w,
            h);
        headerIcon.paint(painter, iconRect, Qt::AlignCenter);
    }

private:
    const QHeaderView *_header = nullptr;
    QSize _iconSize;
};

} // namespace

namespace main_window_ui {

QTableWidgetItem *makeTableItem(const QString &text, Qt::Alignment alignment)
{
    auto *item = makeManaged<QTableWidgetItem>(text);
    item->setTextAlignment(alignment);
    return item;
}

QTableWidgetItem *makeCenteredTableItem(const QString &text)
{
    return makeTableItem(text, Qt::AlignCenter);
}

QString toQString(std::string_view sv)
{
    return QString::fromStdString(std::string(sv));
}

QString playerNameOrDash(const std::shared_ptr<Player> &player)
{
    return player ? QString::fromStdString(player->getFullName()) : QStringLiteral("—");
}

bool isMatchInPast(const Match &match)
{
    std::time_t matchEpoch = 0;
    QDate d;
    if (QTime t; !ScheduleValidator::parseDateTimeString(match.getDate().toString(), matchEpoch, d, t)) {
        return false;
    }
    const auto nowEpoch = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    return matchEpoch < nowEpoch;
}

void prepareSpinAndEditWidgets(const QWidget *root)
{
    if (!root) {
        return;
    }
    for (auto *spin : root->findChildren<QAbstractSpinBox *>()) {
        spin->setButtonSymbols(QAbstractSpinBox::UpDownArrows);
        spin->setReadOnly(false);
        spin->setEnabled(true);
        spin->setFocusPolicy(Qt::StrongFocus);
        if (auto *lineEdit = spin->findChild<QLineEdit *>()) {
            lineEdit->setReadOnly(false);
            lineEdit->setEnabled(true);
        }
    }
    for (auto *lineEdit : root->findChildren<QLineEdit *>()) {
        lineEdit->setReadOnly(false);
        lineEdit->setEnabled(true);
        lineEdit->setFocusPolicy(Qt::StrongFocus);
    }
}

QIcon winBadgeIcon()
{
    static const QIcon icon = makeBadgeIcon(QColor(QStringLiteral("#3e7c59")), 0);
    return icon;
}

QIcon drawBadgeIcon()
{
    static const QIcon icon = makeBadgeIcon(QColor(QStringLiteral("#59657d")), 1);
    return icon;
}

QIcon lossBadgeIcon()
{
    static const QIcon icon = makeBadgeIcon(QColor(QStringLiteral("#8f464c")), 2);
    return icon;
}

void useCenteredHeaderIcons(QHeaderView *header, const QSize &iconSize)
{
    if (!header || header->orientation() != Qt::Horizontal) {
        return;
    }
    if (const auto *tableView = qobject_cast<const QTableView *>(header->parentWidget()); !tableView) {
        return;
    }
    header->setProperty("centeredIconSize", iconSize);
    header->viewport()->update();
}

void paintCenteredHeaderSection(const QHeaderView *header, QPainter *painter, const QRect &rect, int logicalIndex)
{
    if (!header) {
        return;
    }
    const QSize iconSize = header->property("centeredIconSize").toSize();
    if (!iconSize.isValid()) {
        return;
    }
    const CenteredIconHeaderPainter helper(header, iconSize);
    helper.paintSection(painter, rect, logicalIndex);
}

void applyBlueTheme()
{
    QPalette pal = QApplication::palette();
    pal.setColor(QPalette::Highlight, QColor("#744f76"));
    pal.setColor(QPalette::HighlightedText, QColor("#ffffff"));
    QApplication::setPalette(pal);

    const QString style = R"(
QWidget { background-color: #2e303a; color: #f2f1f7; font-size: 13px; }
QMainWindow, QDialog, QMessageBox { background-color: #2e303a; }
QTableView, QTableWidget {
    background-color: #383b48;
    gridline-color: #525669;
    selection-background-color: #744f76;
    selection-color: #ffffff;
    border: 1px solid #525669;
    border-radius: 0px;
}
QTableView::item:selected, QTableWidget::item:selected {
    background-color: #744f76;
    color: #ffffff;
}
QTableView::item:selected:!active, QTableWidget::item:selected:!active {
    background-color: #5d3f5f;
    color: #f7f6fb;
}
QHeaderView::section {
    background-color: #454858;
    color: #f2f1f7;
    border: none;
    border-right: 1px solid #585c70;
    border-bottom: 1px solid #585c70;
    padding: 4px 6px;
    font-weight: 600;
}
QScrollBar:vertical {
    background: #323542;
    width: 11px;
    margin: 2px;
    border-radius: 5px;
}
QScrollBar::handle:vertical {
    background: #6a627d;
    min-height: 24px;
    border-radius: 5px;
}
QScrollBar::handle:vertical:hover {
    background: #9f7e9e;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0px;
}
QScrollBar:horizontal {
    background: #323542;
    height: 11px;
    margin: 2px;
    border-radius: 5px;
}
QScrollBar::handle:horizontal {
    background: #6a627d;
    min-width: 24px;
    border-radius: 5px;
}
QScrollBar::handle:horizontal:hover {
    background: #9f7e9e;
}
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0px;
}
QLineEdit, QSpinBox, QComboBox, QDateEdit, QTimeEdit, QListWidget {
    background-color: #383b48;
    color: #f2f1f7;
    border: 1px solid #585c70;
    border-radius: 10px;
    padding: 6px 10px;
    min-height: 30px;
}
QSpinBox QLineEdit, QDateEdit QLineEdit, QTimeEdit QLineEdit {
    background-color: #383b48;
    border: none;
    padding: 2px 4px;
    min-height: 22px;
    color: #f2f1f7;
}
QLineEdit:focus, QSpinBox:focus, QComboBox:focus, QDateEdit:focus, QTimeEdit:focus, QListWidget:focus {
    border-color: #c9a8c7;
}
QListWidget::item:selected {
    background-color: #744f76;
    color: #ffffff;
}
QPushButton {
    background-color: #9f7e9e;
    color: #f7f6fb;
    border: 1px solid #b594b4;
    border-radius: 12px;
    padding: 10px 18px;
    font-weight: 600;
    min-height: 20px;
}
QPushButton:hover {
    background-color: #b895b7;
    border-color: #d2b2d1;
}
QPushButton:pressed {
    background-color: #846583;
}
QPushButton:disabled {
    background-color: #3d404e;
    border-color: #4b4e60;
    color: #9194a6;
}
QTabWidget::pane {
    border: 1px solid #525669;
    border-radius: 10px;
    background-color: #2e303a;
}
QTabBar::tab {
    background: #383b48;
    color: #e4e2ee;
    border: 1px solid #525669;
    border-top-left-radius: 10px;
    border-top-right-radius: 10px;
    padding: 8px 18px;
    margin-right: 4px;
}
QTabBar::tab:selected {
    background: #b694b4;
    color: #23242c;
    font-weight: 600;
}
QMenuBar, QMenu {
    background-color: #383b48;
    color: #f2f1f7;
}
QMenuBar::item:selected, QMenu::item:selected {
    background: #b694b4;
    color: #23242c;
}
QToolTip {
    background-color: #383b48;
    color: #f2f1f7;
    border: 1px solid #c9a8c7;
    border-radius: 8px;
    padding: 6px;
}
QStatusBar {
    background-color: #383b48;
    color: #e4e2ee;
    border-top: 1px solid #525669;
}
)";

    if (qApp) {
        qApp->setStyleSheet(style);
    }
}

}
