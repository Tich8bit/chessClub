#include "mainWindowExtraTabs.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QString>
#include <QStringList>
#include <QTabWidget>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QWidget>

#include "chessClub.h"
#include "exceptions/exception.h"
#include "files.h"
#include "mainWindowUiHelpers.h"
#include "mainWindow.h"

namespace {

using main_window_ui::makeManaged;
using main_window_ui::makeOwned;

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

QWidget *buildViewerPage(const QString &objectName)
{
    auto *page = makeManaged<QWidget>();
    auto *pageLayout = makeOwned<QVBoxLayout>(page);
    pageLayout->setContentsMargins(8, 8, 8, 8);
    pageLayout->setSpacing(10);

    auto *viewer = makeOwned<QTextEdit>(page);
    viewer->setObjectName(objectName);
    viewer->setReadOnly(true);
    viewer->setLineWrapMode(QTextEdit::NoWrap);

    pageLayout->addWidget(viewer, 1);
    return page;
}

void refreshTextViewer(QTextEdit *viewer, const char *fileName, const QString &emptyMessage)
{
    if (!viewer) {
        return;
    }
    const QString path = extraFilePath(fileName);
    QFile file(path);
    const QString nextText = (file.exists() && file.open(QIODevice::ReadOnly | QIODevice::Text))
        ? QString::fromUtf8(file.readAll())
        : emptyMessage;

    if (viewer->toPlainText() != nextText) {
        viewer->setPlainText(nextText);
    }
}

void syncAndRefreshReport(MainWindow &win, const chessClub *club, QTextEdit *reportView)
{
    if (club) {
        try {
            StorageManager::generateReport(extraFilePath(REPORT_FILE).toStdString(), *club);
        } catch (const ChessException &e) {
            QMessageBox::warning(&win, QStringLiteral("Ошибка отчёта"), e.what());
        }
    }
    refreshTextViewer(reportView, REPORT_FILE, QStringLiteral("Отчёт пока не сформирован."));
}

} // namespace

namespace main_window_extra_tabs {

void appendExtraTabs(MainWindow &, const chessClub *, QTabWidget &tabs)
{
    tabs.addTab(buildViewerPage(QStringLiteral("reportTabViewer")), QStringLiteral("Отчёт"));
    tabs.addTab(buildViewerPage(QStringLiteral("logsTabViewer")), QStringLiteral("Логи"));
}

void refreshExtraTabs(MainWindow &win, const chessClub *club, const QTabWidget &tabs)
{
    auto *reportView = tabs.findChild<QTextEdit *>(QStringLiteral("reportTabViewer"));
    auto *logsView = tabs.findChild<QTextEdit *>(QStringLiteral("logsTabViewer"));

    syncAndRefreshReport(win, club, reportView);
    refreshTextViewer(logsView, LOG_FILE, QStringLiteral("Журнал действий пока пуст."));
}

} // namespace main_window_extra_tabs
