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
#include <QSizePolicy>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QWidget>

#include "chessClub.h"
#include "exceptions/exception.h"
#include "files.h"
#include "mainWindowUiHelpers.h"
#include "mainwindow.h"

namespace {

using main_window_ui::makeManaged;
using main_window_ui::makeOwned;

constexpr auto LOG_FILE    = "journal.log";
constexpr auto REPORT_FILE = "report.txt";
constexpr int SIDE_BUTTON_HEIGHT = 40;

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

void configureActionButton(QPushButton *button, int width)
{
    if (!button) {
        return;
    }
    button->setFixedSize(width, SIDE_BUTTON_HEIGHT);
    button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

QWidget *wrapWithRightButton(QWidget *mainWidget, QPushButton *button, int buttonWidth)
{
    auto *page = makeManaged<QWidget>();
    auto *pageLayout = makeOwned<QVBoxLayout>(page);
    pageLayout->setContentsMargins(8, 8, 8, 8);
    pageLayout->setSpacing(10);

    mainWidget->setParent(page);
    button->setParent(page);
    configureActionButton(button, buttonWidth);

    auto *bodyLayout = makeManaged<QHBoxLayout>();
    bodyLayout->setSpacing(14);
    bodyLayout->addWidget(mainWidget, 1);

    auto *panelWrapper = makeOwned<QWidget>(page);
    panelWrapper->setFixedWidth(buttonWidth);
    panelWrapper->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);

    auto *sidePanel = makeOwned<QVBoxLayout>(panelWrapper);
    sidePanel->setContentsMargins(0, 0, 0, 0);
    sidePanel->setSpacing(10);
    sidePanel->addWidget(button, 0, Qt::AlignTop);
    sidePanel->addStretch(1);

    bodyLayout->addWidget(panelWrapper, 0);
    pageLayout->addLayout(bodyLayout, 1);
    return page;
}

void buildReportTab(MainWindow &win, const chessClub *club, QTabWidget &tabs)
{
    auto *reportView = makeManaged<QTextEdit>();
    reportView->setObjectName(QStringLiteral("reportTabViewer"));
    reportView->setReadOnly(true);
    reportView->setLineWrapMode(QTextEdit::NoWrap);

    auto *generateBtn = makeManaged<QPushButton>(QStringLiteral("Сформировать отчёт"));
    QWidget *page = wrapWithRightButton(reportView, generateBtn, 190);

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

    QObject::connect(refreshLogsBtn, &QPushButton::clicked, &win, [&win]() {
        win.refreshAll();
    });

    tabs.addTab(page, QStringLiteral("Логи"));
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
    buildReportTab(win, club, tabs);
    buildLogsTab(win, tabs);
}

void refreshExtraTabs(const MainWindow &, const chessClub *club, const QTabWidget &tabs)
{
    if (!club) {
        return;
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
    configureActionButton(refreshBtn, 140);
    configureActionButton(closeBtn, 140);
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

}