#include "mainwindow.h"

#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QCalendarWidget>
#include <QCloseEvent>
#include <QColor>
#include <QComboBox>
#include <QDate>
#include <QDateEdit>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMessageBox>
#include <QMetaObject>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QSpinBox>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTableView>
#include <QTextEdit>
#include <QTime>
#include <QTimeEdit>
#include <QVariant>
#include <QVBoxLayout>
#include <QVector>
#include <QWidget>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "analytics.h"
#include "chestablemodel.h"
#include "chessClub.h"
#include "clubMatchService.h"
#include "clubTournamentService.h"
#include "dialogs.h"
#include "exceptions/exception.h"
#include "files.h"
#include "gamedialog.h"
#include "mainWindowCalendar.h"
#include "mainWindowPlayers.h"
#include "mainWindowTournaments.h"
#include "mainWindowUiHelpers.h"
#include "match.h"
#include "matchResult.h"
#include "matchprotocol.h"
#include "player.h"
#include "schedulevalidator.h"
#include "tournament.h"
#include "tournamentDraw.h"
#include "tournamentSystem.h"

namespace {

using main_window_calendar::mondayOfWeek;
using main_window_ui::configureFixedTable;
using main_window_ui::isMatchInPast;
using main_window_ui::makeCenteredTableItem;
using main_window_ui::makeManaged;
using main_window_ui::makeOwned;
using main_window_ui::makeTableItem;
using main_window_ui::playerNameOrDash;
using main_window_ui::prepareSpinAndEditWidgets;
using main_window_ui::toQString;
using tournament_draw::applyTournamentEloIfCompleted;
using tournament_draw::eloAppliedTournaments;
using tournament_draw::generateDrawPairs;
using tournament_draw::isTournamentCompleted;
using tournament_draw::splitTournamentStages;

constexpr auto STATE_FILE  = "club.txt";
constexpr auto LOG_FILE    = "journal.log";
constexpr auto REPORT_FILE = "report.txt";

std::time_t currentEpochSeconds()
{
    using namespace std::chrono;
    return system_clock::to_time_t(system_clock::now());
}

bool askRuConfirm(QWidget *parent,
                  const QString &title,
                  const QString &text,
                  const QString &yesText = QStringLiteral("Да"),
                  const QString &noText = QStringLiteral("Нет"))
{
    QMessageBox box(parent);
    box.setWindowTitle(title);
    box.setText(text);
    box.setIcon(QMessageBox::Question);
    auto *yesBtn = box.addButton(yesText, QMessageBox::AcceptRole);
    box.addButton(noText, QMessageBox::RejectRole);
    box.setDefaultButton(yesBtn);
    box.exec();
    return box.clickedButton() == yesBtn;
}

QMap<int, Tournament::TimeControl> &standaloneMatchControls()
{
    static QMap<int, Tournament::TimeControl> map;
    return map;
}

QString extractReasonText(const MatchResult &res)
{
    if (!res.isPlayed()) {
        return QStringLiteral("—");
    }
    QString reason = QString::fromStdString(res.reasonToString()).trimmed();
    if (!reason.isEmpty()) {
        return reason;
    }
    const QString detailed = QString::fromStdString(res.toDetailedString()).trimmed();
    if (const int openIdx = detailed.indexOf('('); openIdx >= 0) {
        if (const int closeIdx = detailed.lastIndexOf(')'); closeIdx > openIdx + 1) {
            reason = detailed.mid(openIdx + 1, closeIdx - openIdx - 1).trimmed();
        }
    }
    return reason.isEmpty() ? QStringLiteral("мат") : reason;
}

QString outcomeOnlyLabel(const MatchResult &res)
{
    if (!res.isPlayed()) {
        return QStringLiteral("—");
    }
    using enum MatchResult::Result;
    switch (res.getResult()) {
    case WhiteWin: return QStringLiteral("победа белых");
    case BlackWin: return QStringLiteral("победа чёрных");
    case Draw:     return QStringLiteral("ничья");
    default: {
        const QString detailed = QString::fromStdString(res.toDetailedString()).trimmed();
        return detailed.isEmpty() ? QStringLiteral("завершена") : detailed;
    }
    }
}

QString reasonOnlyLabel(const MatchResult &res)
{
    if (!res.isPlayed()) {
        return QStringLiteral("—");
    }
    return extractReasonText(res);
}

QString matchResultLabel(const Match &match)
{
    return outcomeOnlyLabel(match.getResult());
}

QString matchReasonLabel(const Match &match)
{
    return reasonOnlyLabel(match.getResult());
}

QString matchStatusLabel(const Match &match)
{
    return match.getResult().isPlayed() ? QStringLiteral("Сыграна") : QStringLiteral("Не сыграна");
}

bool isArchivedPlayer(const std::shared_ptr<Player> &player)
{
    return player && player->isArchived();
}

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

QString filePath(const char *name)
{
    return QDir(stateDirectory()).filePath(QString::fromUtf8(name));
}

} // namespace

MainWindow::MainWindow(const QString &clubName, QWidget *parent)
    : QMainWindow(parent)
    , _club(std::make_unique<chessClub>(clubName.toStdString()))
    , _calendarWeekStart(mondayOfWeek(QDate::currentDate()))
{
    setWindowTitle(clubName.isEmpty() ? QStringLiteral("chessClub") : clubName);
    resize(1280, 720);

    buildUi();
    main_window_ui::applyBlueTheme();
    refreshAll();

    statusBar()->showMessage(QStringLiteral("Клуб: %1 · участников: %2")
                                 .arg(QString::fromStdString(std::string(_club->getName())))
                                 .arg(_club->getPlayers().size()));
}

MainWindow::MainWindow(QWidget *parent)
    : MainWindow(QStringLiteral("Гамбит"), parent)
{
}

MainWindow::~MainWindow() = default;

int MainWindow::startupChoice()
{
    QMessageBox box;
    box.setWindowTitle(QStringLiteral("chessClub"));
    box.setText(QStringLiteral("Как начать работу?"));
    box.setInformativeText(QStringLiteral("Загрузка — прочитать club.txt.\n"
                                           "Новый клуб — начать с пустого списка."));
    box.setStyleSheet(
        QStringLiteral("QMessageBox { background-color: #22202c; color: #f2f1f7; border: 1px solid #444057; }"
                       "QLabel { color: #f2f1f7; }"
                       "QPushButton { background-color: #302d3d; color: #f2f1f7; border: 1px solid #4a455e; "
                       "border-radius: 8px; padding: 6px 14px; min-width: 110px; }"
                       "QPushButton:hover { background-color: #3e3a4f; }"
                       "QPushButton:default { background-color: #967395; color: #ffffff; border: 1px solid #b592b4; }"
                       "QPushButton:default:hover { background-color: #ab86aa; }"));

    const auto *loadButton = box.addButton(QStringLiteral("Загрузить club.txt"), QMessageBox::AcceptRole);
    const auto *newButton = box.addButton(QStringLiteral("Новый клуб"), QMessageBox::RejectRole);
    box.setDefaultButton(const_cast<QPushButton *>(loadButton));
    box.exec();

    if (box.clickedButton() == loadButton) return 1;
    if (box.clickedButton() == newButton) return 0;

    return -1;
}

void MainWindow::validateNoTimeConflictsInClubOrCrash() const
{
    if (!_club) {
        return;
    }

    const QVector<ScheduleConflict> conflicts = ScheduleValidator::findAllConflictsInClub(*_club);
    if (!conflicts.isEmpty()) {
        const ScheduleConflict &first = conflicts.first();
        const QString msg = QStringLiteral("CRITICAL SCHEDULE CONFLICT ON LOAD: %1\n").arg(first.reason);
        const QByteArray bytes = msg.toUtf8();
        std::fwrite(bytes.constData(), 1, static_cast<size_t>(bytes.size()), stderr);
        std::fflush(stderr);
        std::abort();
    }
}

void MainWindow::applyStartup(int mode)
{
    _finishedTournaments.clear();
    eloAppliedTournaments().clear();
    standaloneMatchControls().clear();

    if (mode == 1) {
        try {
            auto loaded = std::make_unique<chessClub>(std::string(_club->getName()));
            StorageManager::loadState(filePath(STATE_FILE).toStdString(), *loaded);
            _club = std::move(loaded);
            validateNoTimeConflictsInClubOrCrash();
            populateTournamentParticipantsFromMatches();
            for (const auto &m : _club->getMatches()) {
                if (m && m->getTournamentId() > 0) {
                    _finishedTournaments.insert(m->getTournamentId());
                }
            }
            for (const auto &tournament : _club->getEvents()) {
                if (tournament && isTournamentCompleted(tournament)) {
                    eloAppliedTournaments().insert(tournament->getId());
                }
            }
            _dirty = false;
        } catch (const ChessException &e) {
            QMessageBox::warning(this, QStringLiteral("Загрузка"), e.what());
        }
    }

    refreshAll();
}

void MainWindow::populateTournamentParticipantsFromMatches()
{
    if (!_club) {
        return;
    }

    for (const auto &match : _club->getMatches()) {
        if (!match || match->getTournamentId() <= 0) {
            continue;
        }
        auto tournament = _club->findEventById(match->getTournamentId());
        if (!tournament) {
            continue;
        }

        const int idsToAdd[2] = {
            match->getWhitePlayer() ? match->getWhitePlayer()->getId() : -1,
            match->getBlackPlayer() ? match->getBlackPlayer()->getId() : -1
        };

        for (int pid : idsToAdd) {
            if (pid <= 0) {
                continue;
            }
            const auto &participants = tournament->getParticipants();
            const bool exists = std::ranges::any_of(participants, [pid](const auto &p) {
                return p && p->getId() == pid;
            });
            if (!exists && static_cast<int>(participants.size()) < tournament->getMaxPlayers()) {
                if (auto player = _club->findPlayerById(pid)) {
                    *tournament += player;
                }
            }
        }
    }
}

void MainWindow::autoPersist()
{
    _dirty = true;
}

void MainWindow::saveAndExit()
{
    if (!_club) {
        close();
        return;
    }

    try {
        StorageManager::saveState(filePath(STATE_FILE).toStdString(), *_club);
        StorageManager::generateReport(filePath(REPORT_FILE).toStdString(), *_club);
        _dirty = false;
        logAction(QStringLiteral("сохранены изменения и выполнен выход"));
        _exitingBySave = true;
        close();
    } catch (const ChessException &e) {
        QMessageBox::warning(this, QStringLiteral("Ошибка сохранения"), e.what());
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (!event) {
        return;
    }

    if (_exitingBySave || !_dirty) {
        event->accept();
        return;
    }

    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("Несохранённые изменения"));
    box.setText(QStringLiteral("Есть несохранённые изменения."));
    box.setInformativeText(QStringLiteral("Сохранить изменения в club.txt перед выходом?"));

    const auto *saveBtn = box.addButton(QStringLiteral("Сохранить и выйти"), QMessageBox::AcceptRole);
    const auto *discardBtn = box.addButton(QStringLiteral("Не сохранять"), QMessageBox::DestructiveRole);
    box.addButton(QStringLiteral("Отмена"), QMessageBox::RejectRole);
    box.exec();

    if (box.clickedButton() == saveBtn) {
        event->ignore();
        saveAndExit();
    } else if (box.clickedButton() == discardBtn) {
        event->accept();
    } else {
        event->ignore();
    }
}

QWidget *MainWindow::buildCalendarTab()
{
    return main_window_calendar::buildCalendarTab(*this, _calendarWeekStart, _calendarScroll);
}

void MainWindow::refreshCalendar()
{
    main_window_calendar::refreshCalendar(
        *this,
        _club.get(),
        _calendarScroll,
        _calendarPage,
        _calendarWeekStart,
        standaloneMatchControls());
}

void MainWindow::buildUi()
{
    auto *rootContainer = makeManaged<QWidget>(this);
    auto *rootLayout = makeOwned<QVBoxLayout>(rootContainer);
    rootLayout->setContentsMargins(6, 6, 6, 6);
    rootLayout->setSpacing(6);

    _tabs = makeOwned<QTabWidget>(rootContainer);
    rootLayout->addWidget(_tabs, 1);

    auto *bottomBar = makeManaged<QHBoxLayout>();
    bottomBar->addStretch();
    auto *saveExitBtn = makeOwned<QPushButton>(rootContainer, QStringLiteral("Сохранить и выйти"));
    saveExitBtn->setFixedWidth(190);
    bottomBar->addWidget(saveExitBtn);
    rootLayout->addLayout(bottomBar);

    connect(saveExitBtn, &QPushButton::clicked, this, &MainWindow::saveAndExit);
    setCentralWidget(rootContainer);

    auto attachSideActions = [](QWidget *page, QTableView *view, const QVector<QPushButton *> &buttons) {
        auto *pageLayout = qobject_cast<QVBoxLayout *>(page->layout());
        if (!pageLayout || !view) {
            return;
        }

        pageLayout->removeWidget(view);

        auto *bodyLayout = makeManaged<QHBoxLayout>();
        bodyLayout->setSpacing(14);
        bodyLayout->addWidget(view, 1);

        auto *sidePanel = makeManaged<QVBoxLayout>();
        sidePanel->setSpacing(10);
        for (QPushButton *btn : buttons) {
            btn->setFixedWidth(190);
            btn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
            sidePanel->addWidget(btn);
        }
        sidePanel->addStretch();

        auto *panelWrapper = makeOwned<QWidget>(page);
        panelWrapper->setLayout(sidePanel);
        panelWrapper->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
        bodyLayout->addWidget(panelWrapper, 0);

        pageLayout->addLayout(bodyLayout, 1);
    };

    {
        auto *page = buildTableTab(_playersTab, main_window_players::playerHeaders());
        configureFixedTable(_playersTab.view, {65, 280, 105, 105, 105, 65, 65, 65});

        auto *add = makeOwned<QPushButton>(page, QStringLiteral("Добавить"));
        auto *remove = makeOwned<QPushButton>(page, QStringLiteral("Удалить"));
        attachSideActions(page, _playersTab.view, {add, remove});

        connect(add, &QPushButton::clicked, this, [this]() {
            if (_club) main_window_players::addPlayer(*this, *_club);
        });
        connect(remove, &QPushButton::clicked, this, [this]() {
            if (_club) main_window_players::deletePlayer(*this, *_club, selectedId(_playersTab));
        });
        connect(_playersTab.view, &QTableView::doubleClicked, this, [this](const QModelIndex &) {
            if (_club) main_window_players::showPlayerHistory(*this, *_club, selectedId(_playersTab));
        });

        _tabs->addTab(page, QStringLiteral("Игроки"));
    }

    {
        auto *page = buildTableTab(_tournamentsTab, main_window_tournaments::tournamentHeaders());
        configureFixedTable(_tournamentsTab.view, {65, 260, 115, 200, 105, 115, 85, 135});

        auto *add = makeOwned<QPushButton>(page, QStringLiteral("Добавить"));
        auto *remove = makeOwned<QPushButton>(page, QStringLiteral("Удалить"));
        attachSideActions(page, _tournamentsTab.view, {add, remove});

        connect(add, &QPushButton::clicked, this, [this]() {
            if (_club) main_window_tournaments::addTournament(*this, *_club);
        });
        connect(remove, &QPushButton::clicked, this, [this]() {
            if (_club) main_window_tournaments::deleteTournament(*this, *_club, _finishedTournaments, selectedId(_tournamentsTab));
        });
        connect(_tournamentsTab.view, &QTableView::doubleClicked, this, [this](const QModelIndex &) {
            if (_club) main_window_tournaments::showTournamentInfo(*this, *_club, _finishedTournaments, selectedId(_tournamentsTab));
        });

        _tabs->addTab(page, QStringLiteral("Турниры"));
    }

    {
        auto *page = buildTableTab(_matchesTab,
            {QStringLiteral("ID"), QStringLiteral("Белые"), QStringLiteral("Чёрные"),
             QStringLiteral("Дата"), QStringLiteral("Статус"), QStringLiteral("Результат"),
             QStringLiteral("Причина"), QStringLiteral("Турнир")}, true);
        configureFixedTable(_matchesTab.view, {65, 195, 195, 160, 115, 145, 140, 85});

        auto *add = makeOwned<QPushButton>(page, QStringLiteral("Добавить"));
        auto *remove = makeOwned<QPushButton>(page, QStringLiteral("Удалить"));
        auto *saveProto = makeOwned<QPushButton>(page, QStringLiteral("Сохранить протокол"));
        auto *viewProto = makeOwned<QPushButton>(page, QStringLiteral("Протокол"));
        attachSideActions(page, _matchesTab.view, {add, remove, saveProto, viewProto});

        connect(add, &QPushButton::clicked, this, &MainWindow::addMatch);
        connect(remove, &QPushButton::clicked, this, &MainWindow::deleteMatch);
        connect(saveProto, &QPushButton::clicked, this, &MainWindow::saveMatchProtocolAction);
        connect(viewProto, &QPushButton::clicked, this, &MainWindow::viewMatchProtocolAction);
        connect(_matchesTab.view, &QTableView::doubleClicked, this,
                [this](const QModelIndex &) { playMatch(); });

        _tabs->addTab(page, QStringLiteral("Матчи"));
    }

    {
        _calendarPage = buildCalendarTab();
        _tabs->addTab(_calendarPage, QStringLiteral("Календарь"));
    }

    {
        auto *archivePage = makeManaged<QWidget>();
        auto *archiveLayout = makeOwned<QVBoxLayout>(archivePage);
        archiveLayout->setSpacing(10);

        auto *playersTable = makeOwned<QTableWidget>(archivePage);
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
        playersTable->verticalHeader()->setVisible(false);

        auto *restoreBtn = makeOwned<QPushButton>(archivePage, QStringLiteral("Восстановить из архива"));
        restoreBtn->setFixedWidth(210);

        auto *bodyLayout = makeManaged<QHBoxLayout>();
        bodyLayout->setSpacing(14);
        bodyLayout->addWidget(playersTable, 1);

        auto *sidePanel = makeManaged<QVBoxLayout>();
        sidePanel->setSpacing(10);
        sidePanel->addWidget(restoreBtn);
        sidePanel->addStretch();

        auto *panelWrapper = makeOwned<QWidget>(archivePage);
        panelWrapper->setLayout(sidePanel);
        panelWrapper->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
        bodyLayout->addWidget(panelWrapper, 0);
        archiveLayout->addLayout(bodyLayout, 1);

        auto openArchivedHistory = [this, playersTable]() {
            if (!_club) {
                return;
            }
            const int row = playersTable->currentRow();
            if (row < 0 || !playersTable->item(row, 0)) {
                message(QStringLiteral("Выберите игрока в архиве."));
                return;
            }
            const int id = playersTable->item(row, 0)->data(Qt::UserRole).toInt();
            main_window_players::showPlayerHistory(*this, *_club, id);
        };

        connect(playersTable, &QTableWidget::doubleClicked, this,
                [openArchivedHistory](const QModelIndex &) { openArchivedHistory(); });

        connect(restoreBtn, &QPushButton::clicked, this, [this, playersTable]() {
            if (!_club) return;
            const int row = playersTable->currentRow();
            if (row < 0 || !playersTable->item(row, 0)) {
                message(QStringLiteral("Выберите игрока в архиве."));
                return;
            }
            const int id = playersTable->item(row, 0)->data(Qt::UserRole).toInt();
            if (ClubAnalytics::unarchivePlayer(*_club, id)) {
                logAction(QStringLiteral("восстановлен из архива игрок ID=%1").arg(id));
                autoPersist();
                refreshAll();
                statusBar()->showMessage(QStringLiteral("Игрок ID %1 восстановлен.").arg(id), 4000);
            }
        });

        _tabs->addTab(archivePage, QStringLiteral("Архив"));
    }

    {
        auto *reportPage = makeManaged<QWidget>();
        auto *reportLayout = makeOwned<QVBoxLayout>(reportPage);
        reportLayout->setSpacing(10);

        auto *reportView = makeOwned<QTextEdit>(reportPage);
        reportView->setObjectName(QStringLiteral("reportTabViewer"));
        reportView->setReadOnly(true);
        reportView->setLineWrapMode(QTextEdit::NoWrap);

        auto *generateBtn = makeOwned<QPushButton>(reportPage, QStringLiteral("Сформировать отчёт"));
        generateBtn->setFixedWidth(190);

        auto *bodyLayout = makeManaged<QHBoxLayout>();
        bodyLayout->setSpacing(14);
        bodyLayout->addWidget(reportView, 1);

        auto *sidePanel = makeManaged<QVBoxLayout>();
        sidePanel->setSpacing(10);
        sidePanel->addWidget(generateBtn);
        sidePanel->addStretch();

        auto *panelWrapper = makeOwned<QWidget>(reportPage);
        panelWrapper->setLayout(sidePanel);
        panelWrapper->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
        bodyLayout->addWidget(panelWrapper, 0);
        reportLayout->addLayout(bodyLayout, 1);

        connect(generateBtn, &QPushButton::clicked, this, [this, reportView]() {
            try {
                const QString path = filePath(REPORT_FILE);
                StorageManager::generateReport(path.toStdString(), *_club);
                logAction(QStringLiteral("сформирован отчёт report.txt"));
                if (QFile f(path); f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    reportView->setPlainText(QString::fromUtf8(f.readAll()));
                    f.close();
                }
                statusBar()->showMessage(QStringLiteral("Отчёт записан в report.txt"), 4000);
            } catch (const ChessException &e) {
                QMessageBox::warning(this, QStringLiteral("Ошибка отчёта"), e.what());
            }
        });

        _tabs->addTab(reportPage, QStringLiteral("Отчёт"));
    }

    {
        auto *logsPage = makeManaged<QWidget>();
        auto *logsLayout = makeOwned<QVBoxLayout>(logsPage);
        logsLayout->setSpacing(10);

        auto *logsView = makeOwned<QTextEdit>(logsPage);
        logsView->setObjectName(QStringLiteral("logsTabViewer"));
        logsView->setReadOnly(true);
        logsView->setLineWrapMode(QTextEdit::NoWrap);

        auto *refreshLogsBtn = makeOwned<QPushButton>(logsPage, QStringLiteral("Обновить логи"));
        refreshLogsBtn->setFixedWidth(190);

        auto *bodyLayout = makeManaged<QHBoxLayout>();
        bodyLayout->setSpacing(14);
        bodyLayout->addWidget(logsView, 1);

        auto *sidePanel = makeManaged<QVBoxLayout>();
        sidePanel->setSpacing(10);
        sidePanel->addWidget(refreshLogsBtn);
        sidePanel->addStretch();

        auto *panelWrapper = makeOwned<QWidget>(logsPage);
        panelWrapper->setLayout(sidePanel);
        panelWrapper->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
        bodyLayout->addWidget(panelWrapper, 0);
        logsLayout->addLayout(bodyLayout, 1);

        connect(refreshLogsBtn, &QPushButton::clicked, this, [this]() {
            refreshAll();
        });

        _tabs->addTab(logsPage, QStringLiteral("Логи"));
    }

    connect(_tabs, &QTabWidget::currentChanged, this, [this](int) {
        refreshAll();
    });
}

QWidget *MainWindow::buildTableTab(Tab &tab, [[maybe_unused]] const QStringList &headers, bool withMatchStatusFilter)
{
    tab.model = makeOwned<ChessTableModel>(this);
    tab.proxy = makeOwned<QSortFilterProxyModel>(this);
    tab.proxy->setSourceModel(tab.model);
    tab.proxy->setSortRole(static_cast<int>(ChessTableModel::Roles::SortRole));
    tab.proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    tab.proxy->setFilterKeyColumn(-1);

    auto *page = makeManaged<QWidget>();

    tab.view = makeOwned<QTableView>(page);
    tab.view->setModel(tab.proxy);
    tab.view->setSortingEnabled(true);
    tab.view->setSelectionBehavior(QAbstractItemView::SelectRows);
    tab.view->setSelectionMode(QAbstractItemView::SingleSelection);
    tab.view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tab.view->verticalHeader()->setVisible(false);
    tab.view->horizontalHeader()->setStretchLastSection(false);
    tab.view->horizontalHeader()->setSectionsMovable(false);
    tab.view->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    tab.view->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    tab.filter = makeOwned<QLineEdit>(page);
    tab.filter->setPlaceholderText(QStringLiteral("Фильтр по таблице..."));

    auto *layout = makeOwned<QVBoxLayout>(page);
    layout->addWidget(tab.filter);

    if (withMatchStatusFilter) {
        auto *filterRow = makeManaged<QHBoxLayout>();
        filterRow->setSpacing(10);

        tab.statusFilter = makeOwned<QComboBox>(page);
        tab.statusFilter->addItem(QStringLiteral("Все матчи"), 0);
        tab.statusFilter->addItem(QStringLiteral("Несыгранные"), 1);
        tab.statusFilter->addItem(QStringLiteral("Сыгранные"), 2);
        tab.statusFilter->setMinimumWidth(160);

        auto *tournamentFilter = makeOwned<QComboBox>(page);
        tournamentFilter->setObjectName(QStringLiteral("matchTournamentFilter"));
        tournamentFilter->addItem(QStringLiteral("Все турниры и вне турнира"), -999);
        tournamentFilter->addItem(QStringLiteral("Только вне турнира"), 0);
        tournamentFilter->setMinimumWidth(220);

        filterRow->addWidget(tab.statusFilter);
        filterRow->addWidget(tournamentFilter);
        filterRow->addStretch();
        layout->addLayout(filterRow);

        connect(tab.statusFilter, &QComboBox::currentIndexChanged, this, [this]() { refreshMatches(); });
        connect(tournamentFilter, &QComboBox::currentIndexChanged, this, [this]() { refreshMatches(); });
    }

    layout->addWidget(tab.view, 1);

    Tab *tabPtr = &tab;
    connect(tab.filter, &QLineEdit::textChanged, this, [tabPtr](const QString &text) {
        tabPtr->proxy->setFilterFixedString(text);
    });

    return page;
}

void MainWindow::openTextFileDialog(const QString &title, const QString &path)
{
    QFile file(path);
    if (!file.exists()) {
        message(QStringLiteral("Файл не найден:\n%1").arg(QDir::toNativeSeparators(path)));
        return;
    }

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::warning(this, QStringLiteral("Ошибка чтения"),
                             QStringLiteral("Не удалось открыть файл:\n%1").arg(QDir::toNativeSeparators(path)));
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(title);
    dialog.resize(780, 540);

    auto *layout = makeOwned<QVBoxLayout>(&dialog);
    auto *viewer = makeOwned<QTextEdit>(&dialog);
    viewer->setReadOnly(true);
    viewer->setLineWrapMode(QTextEdit::NoWrap);
    viewer->setPlainText(QString::fromUtf8(file.readAll()));
    file.close();

    auto *buttons = makeManaged<QHBoxLayout>();
    auto *refreshBtn = makeOwned<QPushButton>(&dialog, QStringLiteral("Обновить"));
    auto *closeBtn = makeOwned<QPushButton>(&dialog, QStringLiteral("Закрыть"));
    buttons->addWidget(refreshBtn);
    buttons->addStretch();
    buttons->addWidget(closeBtn);

    layout->addWidget(viewer, 1);
    layout->addLayout(buttons);

    connect(refreshBtn, &QPushButton::clicked, &dialog, [&dialog, viewer, path]() {
        if (QFile f(path); f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            viewer->setPlainText(QString::fromUtf8(f.readAll()));
            f.close();
        } else {
            QMessageBox::warning(&dialog, QStringLiteral("Ошибка чтения"),
                                 QStringLiteral("Не удалось перечитать файл."));
        }
    });
    connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}

void MainWindow::openTournamentMatch(QWidget *parent, int tournamentId, int matchId)
{
    if (_club) {
        main_window_tournaments::openTournamentMatch(*this, *_club, parent, tournamentId, matchId);
    }
}

void MainWindow::openStandaloneMatch(int matchId, Tournament::TimeControl control)
{
    auto match = _club ? _club->findMatchById(matchId) : nullptr;
    const bool readOnly = match && isMatchInPast(*match);
    GameDialog dlg(_club.get(), matchId, control, this, readOnly);
    dlg.exec();
    autoPersist();
    refreshAll();
}

void MainWindow::refreshAll()
{
    if (_club) {
        main_window_players::refreshPlayers(*this, *_club, _playersTab);
        main_window_tournaments::refreshTournaments(*this, *_club, _tournamentsTab, _finishedTournaments);
    }
    refreshMatches();
    refreshCalendar();

    if (_club && _tabs) {
        if (auto *archiveTable = _tabs->findChild<QTableWidget *>(QStringLiteral("archivePlayersTable"))) {
            QVector<std::shared_ptr<Player>> archPlayers;
            for (const auto &p : _club->getPlayers()) {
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

        if (auto *reportView = _tabs->findChild<QTextEdit *>(QStringLiteral("reportTabViewer"))) {
            if (QFile f(filePath(REPORT_FILE)); f.exists() && f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                reportView->setPlainText(QString::fromUtf8(f.readAll()));
                f.close();
            } else {
                reportView->setPlainText(
                    QStringLiteral("Отчёт ещё не сформирован. Нажмите «Сформировать отчёт» справа."));
            }
        }

        if (auto *logsView = _tabs->findChild<QTextEdit *>(QStringLiteral("logsTabViewer"))) {
            if (QFile f(filePath(LOG_FILE)); f.exists() && f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                logsView->setPlainText(QString::fromUtf8(f.readAll()));
                f.close();
            } else {
                logsView->setPlainText(QStringLiteral("Журнал действий пока пуст."));
            }
        }
    }
}

void MainWindow::refreshMatches()
{
    auto *tournamentFilter = _matchesTab.view
        ? _matchesTab.view->parentWidget()->findChild<QComboBox *>(QStringLiteral("matchTournamentFilter"))
        : nullptr;

    if (tournamentFilter) {
        const int prevVal = tournamentFilter->currentData().toInt();
        const QSignalBlocker blocker(tournamentFilter);
        tournamentFilter->clear();
        tournamentFilter->addItem(QStringLiteral("Все матчи"), -999);
        tournamentFilter->addItem(QStringLiteral("Вне турнира"), 0);
        for (const auto &tournament : _club->getEvents()) {
            if (tournament && !tournament->isArchived()) {
                tournamentFilter->addItem(
                    QStringLiteral("Турнир #%1 · %2").arg(tournament->getId()).arg(toQString(tournament->getTitle())),
                    tournament->getId());
            }
        }
        const int foundIdx = tournamentFilter->findData(prevVal);
        tournamentFilter->setCurrentIndex(foundIdx >= 0 ? foundIdx : 0);
    }

    const int filterMode = _matchesTab.statusFilter ? _matchesTab.statusFilter->currentData().toInt() : 0;
    const int tournamentFilterId = tournamentFilter ? tournamentFilter->currentData().toInt() : -999;

    QVector<ChessTableModel::Row> rows;
    for (const auto &match : _club->getMatches()) {
        if (!match || match->isArchived()) {
            continue;
        }

        const int tid = match->getTournamentId();
        if ((tournamentFilterId == 0 && tid > 0) || (tournamentFilterId > 0 && tid != tournamentFilterId)) {
            continue;
        }

        if (const bool played = match->getResult().isPlayed();
            (filterMode == 1 && played) || (filterMode == 2 && !played)) {
            continue;
        }

        const bool whiteArchived = isArchivedPlayer(match->getWhitePlayer());
        const bool blackArchived = isArchivedPlayer(match->getBlackPlayer());
        const QString whiteName = playerNameOrDash(match->getWhitePlayer())
            + (whiteArchived ? QStringLiteral(" [архив]") : QString());
        const QString blackName = playerNameOrDash(match->getBlackPlayer())
            + (blackArchived ? QStringLiteral(" [архив]") : QString());
        const QString dateStr = QString::fromStdString(match->getDate().toString());
        const QString statusStr = matchStatusLabel(*match);
        const QString resultStr = matchResultLabel(*match);
        const QString reasonStr = matchReasonLabel(*match);
        const QString tournamentStr = tid > 0 ? QString::number(tid) : QStringLiteral("—");

        ChessTableModel::Row row;
        row.id = match->getId();
        row.muted = false;
        row.mutedColumns = {false, whiteArchived, blackArchived, false, false, false, false, false};
        row.text = QStringList{
            QString::number(match->getId()), whiteName, blackName, dateStr, statusStr, resultStr, reasonStr, tournamentStr
        };
        row.values = QVector<QVariant>{
            match->getId(), whiteName, blackName, dateStr, statusStr, resultStr, reasonStr, tid
        };
        rows.push_back(row);
    }

    _matchesTab.model->resetRows(
        {QStringLiteral("ID"), QStringLiteral("Белые"), QStringLiteral("Чёрные"),
         QStringLiteral("Дата"), QStringLiteral("Статус"), QStringLiteral("Результат"),
         QStringLiteral("Причина"), QStringLiteral("Турнир")}, rows);
    configureFixedTable(_matchesTab.view, {65, 195, 195, 160, 115, 145, 140, 85});
}

int MainWindow::selectedId(const Tab &tab) const
{
    if (!tab.view || !tab.view->selectionModel() || !tab.proxy || !tab.model) {
        return -1;
    }

    const QModelIndex current = tab.view->selectionModel()->currentIndex();
    if (!current.isValid()) {
        return -1;
    }

    const QModelIndex source = tab.proxy->mapToSource(current);
    return tab.model->idAt(source.row());
}

void MainWindow::logAction(const QString &action)
{
    StorageManager::logAction(filePath(LOG_FILE).toStdString(), action.toStdString());
}

void MainWindow::message(const QString &text)
{
    QMessageBox::information(this, QStringLiteral("chessClub"), text);
}

void MainWindow::addMatch()
{
    QVector<std::shared_ptr<Player>> allPlayers;
    for (const auto &player : _club->getPlayers()) {
        if (player && !player->isArchived()) {
            allPlayers.push_back(player);
        }
    }

    if (allPlayers.size() < 2) {
        message(QStringLiteral("Для создания партии нужно минимум 2 активных игрока на вкладке «Игроки»."));
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Новая партия (вне турнира)"));
    dialog.resize(450, 275);

    auto *layout = makeOwned<QVBoxLayout>(&dialog);
    auto *form = makeManaged<QFormLayout>();

    auto *controlCombo = makeOwned<QComboBox>(&dialog);
    controlCombo->addItem(QStringLiteral("Блиц (3:00)"), static_cast<int>(Tournament::TimeControl::Blitz));
    controlCombo->addItem(QStringLiteral("Рапид (10:00)"), static_cast<int>(Tournament::TimeControl::Rapid));
    controlCombo->addItem(QStringLiteral("Классика (30:00)"), static_cast<int>(Tournament::TimeControl::Classic));
    controlCombo->setCurrentIndex(1);

    auto *dateEdit = makeOwned<QDateEdit>(&dialog, QDate::currentDate());
    dateEdit->setCalendarPopup(true);
    dateEdit->setDisplayFormat(QStringLiteral("dd.MM.yyyy"));
    if (auto *cal = dateEdit->calendarWidget()) {
        cal->setMaximumSize(320, 240);
        cal->setGridVisible(true);
    }

    auto *timeEdit = makeOwned<QTimeEdit>(&dialog, QTime(15, 0));
    timeEdit->setDisplayFormat(QStringLiteral("HH:mm"));

    auto *whiteCombo = makeOwned<QComboBox>(&dialog);
    auto *blackCombo = makeOwned<QComboBox>(&dialog);
    auto *availabilityHint = makeOwned<QLabel>(&dialog);
    availabilityHint->setWordWrap(true);

    prepareSpinAndEditWidgets(&dialog);

    auto currentControl = [controlCombo]() {
        return static_cast<Tournament::TimeControl>(controlCombo->currentData().toInt());
    };

    auto isFreeAtSlot = [this, &dialog, dateEdit, timeEdit, currentControl](int playerId) {
        if (!_club || playerId <= 0) {
            return false;
        }
        const std::time_t startEpoch = ScheduleValidator::toLocalEpoch(
            dateEdit->date().year(), dateEdit->date().month(), dateEdit->date().day(),
            timeEdit->time().hour(), timeEdit->time().minute(), 0);
        if (startEpoch < currentEpochSeconds()) {
            return false;
        }
        const std::time_t endEpoch = startEpoch
            + static_cast<std::time_t>(ScheduleValidator::estimatedMatchDurationMin(currentControl())) * 60;

        ScheduleSlot slot;
        slot.kind = ScheduleEventKind::Match;
        slot.start = startEpoch;
        slot.end = endEpoch;
        slot.memberIds = {playerId};
        slot.label = dialog.windowTitle();

        return !ScheduleValidator::findConflict(*_club, slot).hasConflict;
    };

    auto *btnBox = makeOwned<QDialogButtonBox>(&dialog, QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto *okBtn = btnBox->button(QDialogButtonBox::Ok);

    auto rebuildPlayerCombos = [&]() {
        const int prevWhiteId = whiteCombo->currentData().toInt();
        const int prevBlackId = blackCombo->currentData().toInt();

        QVector<std::shared_ptr<Player>> freePlayers;
        for (const auto &p : allPlayers) {
            if (isFreeAtSlot(p->getId())) {
                freePlayers.push_back(p);
            }
        }

        const QSignalBlocker bW(whiteCombo);
        const QSignalBlocker bB(blackCombo);
        whiteCombo->clear();
        blackCombo->clear();

        for (const auto &p : freePlayers) {
            const QString label = QStringLiteral("ID %1 · %2 (рейтинг %3)")
                                      .arg(p->getId())
                                      .arg(QString::fromStdString(p->getFullName()))
                                      .arg(p->getRatings().getClassical());
            whiteCombo->addItem(label, p->getId());
            blackCombo->addItem(label, p->getId());
        }

        const bool inPast = ScheduleValidator::toLocalEpoch(
            dateEdit->date().year(), dateEdit->date().month(), dateEdit->date().day(),
            timeEdit->time().hour(), timeEdit->time().minute(), 0) < currentEpochSeconds();

        if (inPast) {
            availabilityHint->setText(QStringLiteral("Выбрано прошедшее время: создание партии недоступно."));
        } else {
            availabilityHint->setText(QStringLiteral("Свободных игроков на выбранный интервал: %1 из %2")
                                        .arg(freePlayers.size())
                                        .arg(allPlayers.size()));
        }

        if (const int wIdx = whiteCombo->findData(prevWhiteId); wIdx >= 0) {
            whiteCombo->setCurrentIndex(wIdx);
        } else if (whiteCombo->count() > 0) {
            whiteCombo->setCurrentIndex(0);
        }

        if (const int bIdx = blackCombo->findData(prevBlackId);
            bIdx >= 0 && blackCombo->itemData(bIdx).toInt() != whiteCombo->currentData().toInt()) {
            blackCombo->setCurrentIndex(bIdx);
        } else if (blackCombo->count() > 1) {
            blackCombo->setCurrentIndex(whiteCombo->currentIndex() == 0 ? 1 : 0);
        } else if (blackCombo->count() > 0) {
            blackCombo->setCurrentIndex(0);
        }

        const bool canCreate = !inPast && freePlayers.size() >= 2
            && whiteCombo->currentData().toInt() != blackCombo->currentData().toInt();
        if (okBtn) {
            okBtn->setEnabled(canCreate);
        }
    };

    form->addRow(QStringLiteral("Дата:"), dateEdit);
    form->addRow(QStringLiteral("Время:"), timeEdit);
    form->addRow(QStringLiteral("Контроль:"), controlCombo);
    form->addRow(QStringLiteral("Белые:"), whiteCombo);
    form->addRow(QStringLiteral("Чёрные:"), blackCombo);
    layout->addLayout(form);
    layout->addWidget(availabilityHint);
    layout->addWidget(btnBox);

    connect(dateEdit, &QDateEdit::dateChanged, &dialog, rebuildPlayerCombos);
    connect(timeEdit, &QTimeEdit::timeChanged, &dialog, rebuildPlayerCombos);
    connect(controlCombo, &QComboBox::currentIndexChanged, &dialog, rebuildPlayerCombos);
    connect(whiteCombo, &QComboBox::currentIndexChanged, &dialog, [whiteCombo, blackCombo, okBtn]() {
        if (const int wId = whiteCombo->currentData().toInt();
            blackCombo->currentData().toInt() == wId && blackCombo->count() > 1) {
            for (int i = 0; i < blackCombo->count(); ++i) {
                if (blackCombo->itemData(i).toInt() != wId) {
                    blackCombo->setCurrentIndex(i);
                    break;
                }
            }
        }
        if (okBtn) {
            okBtn->setEnabled(whiteCombo->count() >= 2
                && whiteCombo->currentData().toInt() != blackCombo->currentData().toInt());
        }
    });
    connect(blackCombo, &QComboBox::currentIndexChanged, &dialog, [whiteCombo, blackCombo, okBtn]() {
        if (okBtn) {
            okBtn->setEnabled(blackCombo->count() >= 2
                && whiteCombo->currentData().toInt() != blackCombo->currentData().toInt());
        }
    });

    rebuildPlayerCombos();

    connect(btnBox, &QDialogButtonBox::accepted, &dialog, [&dialog, whiteCombo, blackCombo]() {
        if (whiteCombo->currentData().toInt() == blackCombo->currentData().toInt()) {
            QMessageBox::warning(&dialog, QStringLiteral("Проверка игроков"),
                                 QStringLiteral("Игрок не может сыграть партию сам с собой. Выберите разных игроков."));
            return;
        }
        dialog.accept();
    });
    connect(btnBox, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const int whiteId = whiteCombo->currentData().toInt();
    const int blackId = blackCombo->currentData().toInt();
    const Tournament::TimeControl chosenControl = currentControl();

    try {
        const std::time_t startEpoch = ScheduleValidator::toLocalEpoch(
            dateEdit->date().year(), dateEdit->date().month(), dateEdit->date().day(),
            timeEdit->time().hour(), timeEdit->time().minute(), 0);
        if (startEpoch < currentEpochSeconds()) {
            throw ChessException("Нельзя создать партию в прошлом времени.");
        }

        const std::time_t endEpoch = startEpoch
            + static_cast<std::time_t>(ScheduleValidator::estimatedMatchDurationMin(chosenControl)) * 60;

        ScheduleSlot candidate;
        candidate.kind = ScheduleEventKind::Match;
        candidate.start = startEpoch;
        candidate.end = endEpoch;
        candidate.memberIds = {whiteId, blackId};
        candidate.label = QStringLiteral("Партия вне турнира");

        if (const ScheduleConflict conflict = ScheduleValidator::findConflict(*_club, candidate);
            conflict.hasConflict) {
            QMessageBox::warning(this, QStringLiteral("Время занято"), conflict.reason);
            return;
        }

        const int id = _club->nextMatchId();
        const DateTime date(dateEdit->date().day(), dateEdit->date().month(), dateEdit->date().year(),
                            timeEdit->time().hour(), timeEdit->time().minute(), 0);

        auto white = _club->findPlayerById(whiteId);
        auto black = _club->findPlayerById(blackId);
        if (!white || !black) {
            message(QStringLiteral("Игроки не найдены."));
            return;
        }
        _club->matchesService().createMatch(id, white, black, date);
        standaloneMatchControls().insert(id, chosenControl);

        logAction(QStringLiteral("создана партия вне турнира ID=%1").arg(id));
        autoPersist();
        refreshAll();
        statusBar()->showMessage(QStringLiteral("Партия создана, ID %1").arg(id), 4000);
    } catch (const ChessException &e) {
        QMessageBox::warning(this, QStringLiteral("Ошибка создания партии"), e.what());
    }
}

void MainWindow::playMatch()
{
    const int id = selectedId(_matchesTab);
    if (id < 0) {
        message(QStringLiteral("Выберите партию в таблице."));
        return;
    }

    auto match = _club->findMatchById(id);
    if (!match) {
        message(QStringLiteral("Партия не найдена."));
        return;
    }
    if (match->getWhitePlayer() && match->getBlackPlayer()
        && match->getWhitePlayer()->getId() == match->getBlackPlayer()->getId()) {
        message(QStringLiteral("Некорректная партия: игрок не может играть сам с собой."));
        return;
    }
    if (!match->hasGame()) {
        message(QStringLiteral("У этой партии нет истории ходов (она импортирована из старого формата)."));
        return;
    }

    Tournament::TimeControl control = Tournament::TimeControl::Rapid;
    if (match->getTournamentId() > 0) {
        if (auto tournament = _club->findEventById(match->getTournamentId())) {
            control = tournament->getTimeControl();
        }
    } else if (standaloneMatchControls().contains(id)) {
        control = standaloneMatchControls().value(id);
    }

    const bool readOnly = isMatchInPast(*match);
    GameDialog dialog(_club.get(), id, control, this, readOnly);
    dialog.exec();

    if (!readOnly && match->getTournamentId() > 0) {
        if (auto tournament = _club->findEventById(match->getTournamentId())) {
            if (isTournamentCompleted(tournament) && !eloAppliedTournaments().contains(tournament->getId())) {
                applyTournamentEloIfCompleted(tournament);
                logAction(QStringLiteral("начислен/списан ELO за завершение турнира ID=%1").arg(tournament->getId()));
            }
        }
    }

    autoPersist();
    refreshAll();
}

void MainWindow::deleteMatch()
{
    const int id = selectedId(_matchesTab);
    if (id < 0) {
        message(QStringLiteral("Выберите партию в таблице."));
        return;
    }

    auto match = _club->findMatchById(id);
    if (!match) {
        message(QStringLiteral("Партия не найдена."));
        return;
    }

    if (match->getResult().isPlayed()) {
        QMessageBox::warning(this, QStringLiteral("Удаление невозможно"),
                             QStringLiteral("Сыгранную партию удалить нельзя."));
        return;
    }

    if (!askRuConfirm(
            this,
            QStringLiteral("Удаление"),
            QStringLiteral("Удалить несыгранную партию ID %1?").arg(id))) {
        return;
    }

    if (_club->removeMatch(id)) {
        standaloneMatchControls().remove(id);
        logAction(QStringLiteral("удалена партия ID=%1").arg(id));
        autoPersist();
        refreshAll();
        statusBar()->showMessage(QStringLiteral("Партия удалена."), 4000);
    } else {
        message(QStringLiteral("Партия не найдена."));
    }
}

void MainWindow::saveMatchProtocolAction()
{
    const int id = selectedId(_matchesTab);
    if (id < 0) {
        message(QStringLiteral("Выберите партию в таблице."));
        return;
    }

    auto match = _club ? _club->findMatchById(id) : nullptr;
    if (!match) {
        message(QStringLiteral("Партия не найдена."));
        return;
    }

    try {
        const std::string savedPath = match_protocol::saveMatchProtocol(*_club, *match);
        logAction(QStringLiteral("сохранён протокол партии ID=%1").arg(id));
        statusBar()->showMessage(QStringLiteral("Протокол сохранён: %1")
                                     .arg(QDir::toNativeSeparators(QString::fromStdString(savedPath))), 5000);
        message(QStringLiteral("Протокол сохранён в файл:\n%1")
                    .arg(QDir::toNativeSeparators(QString::fromStdString(savedPath))));
    } catch (const ChessException &e) {
        QMessageBox::warning(this, QStringLiteral("Ошибка протокола"), e.what());
    }
}

void MainWindow::viewMatchProtocolAction()
{
    const int id = selectedId(_matchesTab);
    if (id < 0) {
        message(QStringLiteral("Выберите партию в таблице."));
        return;
    }

    auto match = _club ? _club->findMatchById(id) : nullptr;
    if (!match) {
        message(QStringLiteral("Партия не найдена."));
        return;
    }

    if (const QString path = QString::fromStdString(match_protocol::defaultProtocolFilePath(id));
        QFile::exists(path)) {
        openTextFileDialog(QStringLiteral("Протокол партии #%1").arg(id), path);
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Протокол партии #%1").arg(id));
    dialog.resize(620, 520);

    auto *layout = makeOwned<QVBoxLayout>(&dialog);
    auto *viewer = makeOwned<QTextEdit>(&dialog);
    viewer->setReadOnly(true);
    viewer->setLineWrapMode(QTextEdit::NoWrap);
    viewer->setPlainText(QString::fromStdString(match_protocol::buildProtocolText(*_club, *match)));

    auto *closeBtn = makeOwned<QPushButton>(&dialog, QStringLiteral("Закрыть"));
    auto *btnRow = makeManaged<QHBoxLayout>();
    btnRow->addStretch();
    btnRow->addWidget(closeBtn);

    layout->addWidget(viewer, 1);
    layout->addLayout(btnRow);
    connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}