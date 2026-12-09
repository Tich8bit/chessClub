#include "mainWindowUiHelpers.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QColor>
#include <QDate>
#include <QHeaderView>
#include <QLineEdit>
#include <QPalette>
#include <QTime>
#include <chrono>
#include <ctime>
#include <string>

#include "match.h"
#include "player.h"
#include "schedulevalidator.h"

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
    border-radius: 10px;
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
    border: 1px solid #585c70;
    padding: 7px 10px;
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

} // namespace main_window_ui