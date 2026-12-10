#include "mainWindowExtraTabs.h"

#include <QAbstractItemView>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QModelIndex>
#include <QPushButton>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QVector>
#include <QWidget>

#include <memory>

#include "analytics.h"
#include "chessClub.h"
#include "exceptions/exception.h"
#include "files.h"
#include "mainWindowPlayers.h"
#include "mainWindowUiHelpers.h"
#include "mainwindow.h"
#include "player.h"

namespace {

using main_window_ui::configureFixedTable;
using main_window_ui::makeCenteredTableItem;
using main_window_ui::makeManaged;
using main_window_ui::makeOwned;
using main_window_ui::makeTableItem;

constexpr auto LOG_FILE    = "journal.log";
constexpr auto REPORT_FILE = "report.txt";

QString stateDirectory()
{
    const QStringList candidates = {
        QStringLiteral("club.txt"),
        QStringLiteral("../club.txt"),
        QStringLiteral("../../club.txt")
    };
    for (const QString &path : candidates) {
        if (QFileInfo::exists(path)) {
            return QFileInfo(path).absolutePath();
        }
    }
    return QDir::currentPath();
}

QString extraFilePath(const char *name)
{
    return QDir(stateDirectory()).filePath(QString::fromUtf8(name));
}

QWidget *wrapWithRightButton(QWidget *mainWidget, QPushButton *button, int buttonWidth)
{
    auto *page = makeManaged<QWidget>();
    auto *pageLayout = makeOwned<QVBoxLayout>(page);
    pageLayout->setSpacing(10);

    button->setFixedWidth(buttonWidth);

    auto *bodyLayout = makeManaged<QHBoxLayout>();
    bodyLayout->setSpacing(14);
    bodyLayout->addWidget(mainWidget, 1);

    auto *sidePanel = makeManaged<QVBoxLayout>();
    sidePanel->setSpacing(10);
    sidePanel->addWidget(button);
    sidePanel->addStretch();

    auto *panelWrapper = makeOwned<QWidget>(page);
    panelWrapper->setLayout(sidePanel);
    panelWrapper->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);

    bodyLayout->addWidget(panelWrapper, 0);
    pageLayout->addLayout(bodyLayout, 1);
    return page;
}

int selectedArchivedPlayerId(MainWindow &win, const QTableWidget *table)
{
    const int row = table ? table->currentRow() : -1;
    if (row < 0 || !table->item(row, 0)) {
        QMessageBox::information(&win, QStringLiteral("chessClub"),
                               QStringLiteral("Выберите игрока в архиве."));
        return -1;
    }
    return table->item(row, 0)->data(Qt::UserRole).toInt();
}

bool restoreArchivedPlayer(MainWindow &win, const chessClub *club, int playerId)
{
    if (!club || playerId <= 0) {
        return false;
    }
    auto *targetClub = const_cast<chessClub *>(club);
    if (!ClubAnalytics::unarchivePlayer(*targetClub, playerId)) {
        return false;
    }
    win.logAction(QStringLiteral("восстановлен из архива игрок ID=%1").arg(playerId));
    win.autoPersist();
    win.refreshAll();
    win.statusBar()->showMessage(QStringLiteral("Игрок ID %1 восстановлен.").arg(playerId), 4000);
    return true;
}

void buildArchiveTab(MainWindow &win, const chessClub *club, QTabWidget &tabs)
{
    auto *playersTable = makeManaged<QTableWidget>();
    playersTable->setObjectName(QStringLiteral("archivePlayersTable"));
    playersTable->setColumnCount(8);
    playersTable->setHorizontalHeaderLabels({
        QStringLiteral("ID"), QStringLiteral("ФИО"), QStringLiteral("Классика"),
        QStringLiteral("Рапид"), QStringLiteral("Блиц"), QStringLiteral("В"),
        QStringLiteral("Н"), QStringLiteral("П")
    });
    playersTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    playersTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    playersTable->setSelectionMode(QAbstractItemView::SingleSelection);

    auto *restoreBtn = makeManaged<QPushButton>(QStringLiteral("Восстановить из архива"));
    QWidget *page = wrapWithRightButton(playersTable, restoreBtn, 210);
    playersTable->setParent(page);
    restoreBtn->setParent(page);

    QObject::connect(playersTable, &QTableWidget::doubleClicked, &win,
                     [&win, club, playersTable](const QModelIndex &) {
        if (!club) {
            return;
        }
        if (const int id = selectedArchivedPlayerId(win, playersTable); id > 0) {
            main_window_players::showPlayerHistory(win, *club, id);
        }
    });

    QObject::connect(restoreBtn, &QPushButton::clicked, &win,
                     [&win, club, playersTable]() {
        if (!club) {
            return;
        }
        const int id = selectedArchivedPlayerId(win, playersTable);
        restoreArchivedPlayer(win, club, id);
    });

    tabs.addTab(page, QStringLiteral("Архив"));
}

void buildReportTab(MainWindow &win, const chessClub *club, QTabWidget &tabs)
{
    auto *reportView = makeManaged<QTextEdit>();
    reportView->setObjectName(QStringLiteral("reportTabViewer"));
    reportView->setReadOnly(true);
    reportView->setLineWrapMode(QTextEdit::NoWrap);

    auto *generateBtn = makeManaged<QPushButton>(QStringLiteral("Сформировать отчёт"));
    QWidget *page = wrapWithRightButton(reportView, generateBtn, 190);
    reportView->setParent(page);
    generateBtn->setParent(page);

    QObject::connect(generateBtn, &QPushButton::clicked, &win,
                     [&win, club, reportView]() {
        if (!club) {
            return;
        }
        try {
            const QString path = extraFilePath(REPORT_FILE);
            StorageManager::generateReport(path.toStdString(), *club);
            win.logAction(QStringLiteral("сформирован отчёт report.txt"));
            if (QFile f(path); f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                reportView->setPlainText(QString::fromUtf8(f.readAll()));
            }
            win.statusBar()->showMessage(QStringLiteral("Отчёт записан в report.txt"), 4000);
        } catch (const ChessException &e) {
            QMessageBox::warning(&win, QStringLiteral("Ошибка отчёта"), e.what());
        }
    });

    tabs.addTab(page, QStringLiteral("Отчёт"));
}

void buildLogsTab(MainWindow &win, QTabWidget &tabs)
{
    auto *logsView = makeManaged<QTextEdit>();
    logsView->setObjectName(QStringLiteral("logsTabViewer"));
    logsView->setReadOnly(true);
    logsView->setLineWrapMode(QTextEdit::NoWrap);

    auto *refreshLogsBtn = makeManaged<QPushButton>(QStringLiteral("Обновить логи"));
    QWidget *page = wrapWithRightButton(logsView, refreshLogsBtn, 190);
    logsView->setParent(page);
    refreshLogsBtn->setParent(page);

    QObject::connect(refreshLogsBtn, &QPushButton::clicked, &win, [&win]() {
        win.refreshAll();
    });

    tabs.addTab(page, QStringLiteral("Логи"));
}

void refreshArchiveTable(const chessClub &club, QTableWidget *archiveTable)
{
    QVector<std::shared_ptr<Player>> archPlayers;
    for (const auto &p : club.getPlayers()) {
        if (p && p->isArchived()) {
            archPlayers.push_back(p);
        }
    }

    archiveTable->setRowCount(static_cast<int>(archPlayers.size()));
    int rowIdx = 0;
    for (const auto &p : archPlayers) {
        auto *idItem = makeCenteredTableItem(QString::number(p->getId()));
        idItem->setData(Qt::UserRole, p->getId());
        archiveTable->setItem(rowIdx, 0, idItem);
        archiveTable->setItem(rowIdx, 1, makeTableItem(QString::fromStdString(p->getFullName())));
        archiveTable->setItem(rowIdx, 2, makeCenteredTableItem(QString::number(p->getRatings().getClassical())));
        archiveTable->setItem(rowIdx, 3, makeCenteredTableItem(QString::number(p->getRatings().getRapid())));
        archiveTable->setItem(rowIdx, 4, makeCenteredTableItem(QString::number(p->getRatings().getBlitz())));
        archiveTable->setItem(rowIdx, 5, makeCenteredTableItem(QString::number(p->getWins())));
        archiveTable->setItem(rowIdx, 6, makeCenteredTableItem(QString::number(p->getDraws())));
        archiveTable->setItem(rowIdx, 7, makeCenteredTableItem(QString::number(p->getLosses())));
        ++rowIdx;
    }
    configureFixedTable(archiveTable, {65, 280, 105, 105, 105, 65, 65, 65});
}

void refreshTextViewer(QTextEdit *viewer, const char *fileName, const QString &emptyMessage)
{
    if (QFile f(extraFilePath(fileName)); f.exists() && f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        viewer->setPlainText(QString::fromUtf8(f.readAll()));
    } else {
        viewer->setPlainText(emptyMessage);
    }
}

} // namespace

namespace main_window_extra_tabs {

void appendExtraTabs(MainWindow &win, const chessClub *club, QTabWidget &tabs)
{
    buildArchiveTab(win, club, tabs);
    buildReportTab(win, club, tabs);
    buildLogsTab(win, tabs);
}

void refreshExtraTabs(const MainWindow &, const chessClub *club, const QTabWidget &tabs)
{
    if (!club) {
        return;
    }

    if (auto *archiveTable = tabs.findChild<QTableWidget *>(QStringLiteral("archivePlayersTable"))) {
        refreshArchiveTable(*club, archiveTable);
    }
    if (auto *reportView = tabs.findChild<QTextEdit *>(QStringLiteral("reportTabViewer"))) {
        refreshTextViewer(reportView, REPORT_FILE,
                          QStringLiteral("Отчёт ещё не сформирован. Нажмите «Сформировать отчёт» справа."));
    }
    if (auto *logsView = tabs.findChild<QTextEdit *>(QStringLiteral("logsTabViewer"))) {
        refreshTextViewer(logsView, LOG_FILE,
                          QStringLiteral("Журнал действий пока пуст."));
    }
}

void openTextFileDialog(MainWindow &win, const QString &title, const QString &path)
{
    QFile file(path);
    if (!file.exists()) {
        QMessageBox::information(&win, QStringLiteral("chessClub"),
                               QStringLiteral("Файл не найден:\n%1").arg(QDir::toNativeSeparators(path)));
        return;
    }

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::warning(&win, QStringLiteral("Ошибка чтения"),
                             QStringLiteral("Не удалось открыть файл:\n%1").arg(QDir::toNativeSeparators(path)));
        return;
    }

    QDialog dialog(&win);
    dialog.setWindowTitle(title);
    dialog.resize(780, 540);

    auto *layout = makeOwned<QVBoxLayout>(&dialog);
    auto *viewer = makeOwned<QTextEdit>(&dialog);
    viewer->setReadOnly(true);
    viewer->setLineWrapMode(QTextEdit::NoWrap);
    viewer->setPlainText(QString::fromUtf8(file.readAll()));

    auto *buttons = makeManaged<QHBoxLayout>();
    auto *refreshBtn = makeOwned<QPushButton>(&dialog, QStringLiteral("Обновить"));
    auto *closeBtn = makeOwned<QPushButton>(&dialog, QStringLiteral("Закрыть"));
    buttons->addWidget(refreshBtn);
    buttons->addStretch();
    buttons->addWidget(closeBtn);

    layout->addWidget(viewer, 1);
    layout->addLayout(buttons);

    QObject::connect(refreshBtn, &QPushButton::clicked, &dialog,
                     [&dialog, viewer, path]() {
        if (QFile f(path); f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            viewer->setPlainText(QString::fromUtf8(f.readAll()));
        } else {
            QMessageBox::warning(&dialog, QStringLiteral("Ошибка чтения"),
                                 QStringLiteral("Не удалось перечитать файл."));
        }
    });
    QObject::connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}

} // namespace main_window_extra_tabs