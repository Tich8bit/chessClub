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

QString timeControlName(Tournament::TimeControl control)
{
    using enum Tournament::TimeControl;
    switch (control) {
    case Blitz:   return QStringLiteral("Блиц");
    case Rapid:   return QStringLiteral("Рапид");
    case Classic: return QStringLiteral("Классика");
    }
    return QStringLiteral("?");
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

QString formattedResultWithReason(const MatchResult &res)
{
    if (!res.isPlayed()) {
        return QStringLiteral("—");
    }
    const QString base = outcomeOnlyLabel(res);
    if (base == QStringLiteral("победа белых")
        || base == QStringLiteral("победа чёрных")
        || base == QStringLiteral("ничья")) {
        return QStringLiteral("%1 · причина: %2").arg(base, reasonOnlyLabel(res));
    }
    return base;
}

void ensureMatchHasReason([[maybe_unused]] const std::shared_ptr<Match> &match)
{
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

void styleArchivedItem(QTableWidgetItem *item, bool archived)
{
    if (!item || !archived) {
        return;
    }
    item->setForeground(QColor(QStringLiteral("#8e8a9c")));
    QFont f = item->font();
    f.setItalic(true);
    item->setFont(f);
}

bool tournamentHasPlayedMatches(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament) {
        return false;
    }
    const auto &matches = tournament->getMatches();
    return std::ranges::any_of(matches, [](const auto &match) {
        return match && match->getResult().isPlayed();
    });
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

QString systemNameDisplay(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament || !tournament->getSystem()) {
        return {};
    }
    const QString raw = QString::fromStdString(tournament->getSystem()->getName()).trimmed();
    const QString lower = raw.toLower();
    if (lower.contains(QStringLiteral("round")) || lower.contains(QStringLiteral("кругов"))) {
        return QStringLiteral("Круговая");
    }
    if (lower.contains(QStringLiteral("swiss")) || lower.contains(QStringLiteral("швейцар"))) {
        return QStringLiteral("Швейцарская");
    }
    if (lower.contains(QStringLiteral("knockout")) || lower.contains(QStringLiteral("олимп"))
        || lower.contains(QStringLiteral("плей-офф")) || lower.contains(QStringLiteral("выбыван"))) {
        return QStringLiteral("Олимпийская");
    }
    return raw;
}

bool findNextFreeTournamentSlot(const chessClub &club,
                                int whiteId,
                                int blackId,
                                Tournament::TimeControl control,
                                DateTime &outDateTime)
{
    const int durationMin = ScheduleValidator::estimatedMatchDurationMin(control);
    const std::time_t nowEpoch = currentEpochSeconds();

    QDateTime cursor = QDateTime::currentDateTime();
    if (const int minute = cursor.time().minute(); minute == 0) {
        cursor = cursor.addSecs(30 * 60);
    } else if (minute <= 30) {
        cursor.setTime(QTime(cursor.time().hour(), 30, 0));
    } else {
        cursor = cursor.addSecs(60 * 60);
        cursor.setTime(QTime(cursor.time().hour(), 0, 0));
    }

    for (int step = 0; step < 60 * 48; ++step) {
        const QDate d = cursor.date();
        const QTime t = cursor.time();
        const int totalStartMin = t.hour() * 60 + t.minute();

        if (const int totalEndMin = totalStartMin + durationMin; t.hour() >= 10 && totalEndMin <= 22 * 60) {
            const std::time_t startEpoch = ScheduleValidator::toLocalEpoch(
                d.year(), d.month(), d.day(), t.hour(), t.minute(), 0);
            if (startEpoch >= nowEpoch) {
                ScheduleSlot candidate;
                candidate.kind = ScheduleEventKind::Match;
                candidate.start = startEpoch;
                candidate.end = startEpoch + static_cast<std::time_t>(durationMin) * 60;
                candidate.memberIds = {whiteId, blackId};
                candidate.label = QStringLiteral("Партия турнира");

                if (!ScheduleValidator::findConflict(club, candidate).hasConflict) {
                    outDateTime = DateTime(d.day(), d.month(), d.year(), t.hour(), t.minute(), 0);
                    return true;
                }
            }
        }

        cursor = cursor.addSecs(30 * 60);
    }

    return false;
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

void MainWindow::markDirty()
{
    _dirty = true;
}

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
                ensureMatchHasReason(m);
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
    markDirty();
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

bool MainWindow::isTournamentFinished(int tournamentId) const
{
    return _finishedTournaments.contains(tournamentId);
}

QString MainWindow::tournamentStatusLabel(int tournamentId) const
{
    if (const auto t = _club ? _club->findEventById(tournamentId) : nullptr;
        t && isTournamentCompleted(t)) {
        return QStringLiteral("Завершён");
    }
    return isTournamentFinished(tournamentId) ? QStringLiteral("Сформирован") : QStringLiteral("Набор состава");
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
        auto *page = buildTableTab(_playersTab,
            {QStringLiteral("ID"), QStringLiteral("ФИО"), QStringLiteral("Классика"),
             QStringLiteral("Рапид"), QStringLiteral("Блиц"), QStringLiteral("В"),
             QStringLiteral("Н"), QStringLiteral("П")});
        configureFixedTable(_playersTab.view, {65, 280, 105, 105, 105, 65, 65, 65});

        auto *add = makeOwned<QPushButton>(page, QStringLiteral("Добавить"));
        auto *remove = makeOwned<QPushButton>(page, QStringLiteral("Удалить"));
        attachSideActions(page, _playersTab.view, {add, remove});

        connect(add, &QPushButton::clicked, this, &MainWindow::addPlayer);
        connect(remove, &QPushButton::clicked, this, &MainWindow::deletePlayer);
        connect(_playersTab.view, &QTableView::doubleClicked, this,
                [this](const QModelIndex &) { showPlayerHistory(); });

        _tabs->addTab(page, QStringLiteral("Игроки"));
    }

    {
        auto *page = buildTableTab(_tournamentsTab,
            {QStringLiteral("ID"), QStringLiteral("Название"), QStringLiteral("Контроль"),
             QStringLiteral("Система"), QStringLiteral("Участники"), QStringLiteral("Нужно игроков"),
             QStringLiteral("Партии"), QStringLiteral("Статус")});
        configureFixedTable(_tournamentsTab.view, {65, 260, 115, 200, 105, 115, 85, 135});

        auto *add = makeOwned<QPushButton>(page, QStringLiteral("Добавить"));
        auto *remove = makeOwned<QPushButton>(page, QStringLiteral("Удалить"));
        attachSideActions(page, _tournamentsTab.view, {add, remove});

        connect(add, &QPushButton::clicked, this, &MainWindow::addTournament);
        connect(remove, &QPushButton::clicked, this, &MainWindow::deleteTournament);
        connect(_tournamentsTab.view, &QTableView::doubleClicked, this,
                [this](const QModelIndex &) { showTournamentInfo(); });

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
            showPlayerHistoryForId(id);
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

void MainWindow::openArchiveDialog()
{
    if (_tabs) {
        for (int i = 0; i < _tabs->count(); ++i) {
            if (_tabs->tabText(i) == QStringLiteral("Архив")) {
                _tabs->setCurrentIndex(i);
                return;
            }
        }
    }
}

void MainWindow::openTournamentMatch(QWidget *parent, int tournamentId, int matchId)
{
    auto tournament = _club ? _club->findEventById(tournamentId) : nullptr;
    auto match = _club ? _club->findMatchById(matchId) : nullptr;
    if (!tournament || !match) {
        QMessageBox::information(parent, QStringLiteral("Партия"), QStringLiteral("Партия не найдена."));
        return;
    }
    if (match->getWhitePlayer() && match->getBlackPlayer()
        && match->getWhitePlayer()->getId() == match->getBlackPlayer()->getId()) {
        QMessageBox::warning(parent, QStringLiteral("Партия"),
                             QStringLiteral("Некорректная партия: игрок не может играть сам с собой."));
        return;
    }
    if (!match->hasGame()) {
        QMessageBox::information(parent, QStringLiteral("Партия"),
                                 QStringLiteral("У этой партии нет истории ходов (она импортирована из старого формата)."));
        return;
    }

    const bool readOnly = isMatchInPast(*match);
    GameDialog gameDlg(_club.get(), matchId, tournament->getTimeControl(), parent, readOnly);
    gameDlg.exec();
    ensureMatchHasReason(match);

    if (!readOnly && isTournamentCompleted(tournament) && !eloAppliedTournaments().contains(tournamentId)) {
        applyTournamentEloIfCompleted(tournament);
        logAction(QStringLiteral("начислен/списан ELO за завершение турнира ID=%1").arg(tournamentId));
    }

    autoPersist();
    refreshAll();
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
    refreshPlayers();
    refreshTournaments();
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

void MainWindow::refreshPlayers()
{
    QVector<ChessTableModel::Row> rows;

    for (const auto &player : _club->getPlayers()) {
        if (!player || player->isArchived()) {
            continue;
        }

        const QString fullName = QString::fromStdString(player->getFullName());
        const int c = player->getRatings().getClassical();
        const int r = player->getRatings().getRapid();
        const int b = player->getRatings().getBlitz();

        ChessTableModel::Row row;
        row.id = player->getId();
        row.muted = false;
        row.text = QStringList{
            QString::number(player->getId()),
            fullName,
            QString::number(c),
            QString::number(r),
            QString::number(b),
            QString::number(player->getWins()),
            QString::number(player->getDraws()),
            QString::number(player->getLosses())
        };
        row.values = QVector<QVariant>{
            player->getId(),
            fullName,
            c,
            r,
            b,
            player->getWins(),
            player->getDraws(),
            player->getLosses()
        };
        rows.push_back(row);
    }

    _playersTab.model->resetRows(
        {QStringLiteral("ID"), QStringLiteral("ФИО"), QStringLiteral("Классика"),
         QStringLiteral("Рапид"), QStringLiteral("Блиц"), QStringLiteral("В"),
         QStringLiteral("Н"), QStringLiteral("П")}, rows);
    configureFixedTable(_playersTab.view, {65, 280, 105, 105, 105, 65, 65, 65});
}

void MainWindow::refreshTournaments()
{
    QVector<ChessTableModel::Row> rows;

    for (const auto &tournament : _club->getEvents()) {
        if (!tournament || tournament->isArchived()) {
            continue;
        }

        const int tid = tournament->getId();
        const QString titleStr = toQString(tournament->getTitle());
        const QString ctrlStr = timeControlName(tournament->getTimeControl());
        const QString sysStr = systemNameDisplay(tournament);
        const int enrolledCount = static_cast<int>(tournament->getParticipants().size());
        const int matchCount = static_cast<int>(tournament->getMatches().size());
        const QString statusStr = tournamentStatusLabel(tid);

        ChessTableModel::Row row;
        row.id = tid;
        row.muted = isTournamentFinished(tid) || isTournamentCompleted(tournament);
        row.text = QStringList{
            QString::number(tid),
            titleStr,
            ctrlStr,
            sysStr,
            QString::number(enrolledCount),
            QString::number(tournament->getMaxPlayers()),
            QString::number(matchCount),
            statusStr
        };
        row.values = QVector<QVariant>{
            tid,
            titleStr,
            ctrlStr,
            sysStr,
            enrolledCount,
            tournament->getMaxPlayers(),
            matchCount,
            statusStr
        };
        rows.push_back(row);
    }

    _tournamentsTab.model->resetRows(
        {QStringLiteral("ID"), QStringLiteral("Название"), QStringLiteral("Контроль"),
         QStringLiteral("Система"), QStringLiteral("Участники"), QStringLiteral("Нужно игроков"),
         QStringLiteral("Партии"), QStringLiteral("Статус")}, rows);
    configureFixedTable(_tournamentsTab.view, {65, 260, 115, 200, 105, 115, 85, 135});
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

void MainWindow::addPlayer()
{
    AddPlayerDialog dialog(this);
    prepareSpinAndEditWidgets(&dialog);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    try {
        const int id = _club->nextPlayerId();
        _club->addPlayer(std::make_shared<Player>(
            id, dialog.firstName().toStdString(), dialog.lastName().toStdString(),
            dialog.middleName().toStdString(),
            Ratings(dialog.classical(), dialog.rapid(), dialog.blitz()), 0, 0, 0));

        logAction(QStringLiteral("добавлен игрок ID=%1").arg(id));
        autoPersist();
        refreshAll();
        statusBar()->showMessage(QStringLiteral("Игрок добавлен, ID %1").arg(id), 4000);
    } catch (const ChessException &e) {
        QMessageBox::warning(this, QStringLiteral("Ошибка"), e.what());
    }
}

void MainWindow::showPlayerHistoryForId(int id)
{
    if (id < 0) {
        message(QStringLiteral("Выберите игрока в таблице."));
        return;
    }

    auto player = _club->findPlayerById(id);
    if (!player) {
        message(QStringLiteral("Игрок не найден."));
        return;
    }

    const auto matches = ClubAnalytics::matchesOfPlayer(*_club, id);

    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Игрок: %1").arg(QString::fromStdString(player->getFullName())));
    dialog.resize(920, 520);

    auto *mainLayout = makeOwned<QVBoxLayout>(&dialog);
    auto *summaryLabel = makeOwned<QLabel>(&dialog);
    summaryLabel->setText(
        QStringLiteral("<b>%1</b> (ID %2) · Рейтинги: классика %3 / рапид %4 / блиц %5 · В/Н/П: <b>%6 / %7 / %8</b> · Партий: %9")
            .arg(QString::fromStdString(player->getFullName()))
            .arg(id)
            .arg(player->getRatings().getClassical())
            .arg(player->getRatings().getRapid())
            .arg(player->getRatings().getBlitz())
            .arg(player->getWins())
            .arg(player->getDraws())
            .arg(player->getLosses())
            .arg(matches.size()));
    mainLayout->addWidget(summaryLabel);

    auto *subTabs = makeOwned<QTabWidget>(&dialog);
    mainLayout->addWidget(subTabs, 1);

    auto *historyPage = makeOwned<QWidget>(subTabs);
    auto *historyLayout = makeOwned<QVBoxLayout>(historyPage);
    auto *matchesTable = makeOwned<QTableWidget>(historyPage);
    matchesTable->setColumnCount(6);
    matchesTable->setHorizontalHeaderLabels({
        QStringLiteral("Дата"), QStringLiteral("Цвет"), QStringLiteral("Соперник"),
        QStringLiteral("Результат"), QStringLiteral("Причина"), QStringLiteral("Турнир")
    });
    matchesTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    matchesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    matchesTable->setSelectionMode(QAbstractItemView::SingleSelection);
    matchesTable->verticalHeader()->setVisible(false);

    matchesTable->setRowCount(static_cast<int>(matches.size()));
    for (int i = 0; i < static_cast<int>(matches.size()); ++i) {
        const auto &match = matches[static_cast<size_t>(i)];
        const bool isWhite = match->getWhitePlayer() && match->getWhitePlayer()->getId() == id;
        auto opponent = isWhite ? match->getBlackPlayer() : match->getWhitePlayer();
        const bool oppArchived = isArchivedPlayer(opponent);
        const auto result = match->getResult();

        auto outcome = QStringLiteral("—");
        auto reason = QStringLiteral("—");
        if (result.isPlayed()) {
            if (const double score = isWhite ? result.getWhiteScore() : result.getBlackScore(); score >= 1.0) {
                outcome = QStringLiteral("победа");
            } else if (score > 0.0) {
                outcome = QStringLiteral("ничья");
            } else {
                outcome = QStringLiteral("поражение");
            }
            reason = extractReasonText(result);
        }

        QString tournamentLabel = QStringLiteral("—");
        if (match->getTournamentId() > 0) {
            if (auto tournament = _club->findEventById(match->getTournamentId())) {
                tournamentLabel = toQString(tournament->getTitle());
            } else {
                tournamentLabel = QStringLiteral("Турнир #%1").arg(match->getTournamentId());
            }
        }

        auto *oppItem = makeTableItem(
            playerNameOrDash(opponent) + (oppArchived ? QStringLiteral(" [архив]") : QString()));
        styleArchivedItem(oppItem, oppArchived);

        matchesTable->setItem(i, 0, makeCenteredTableItem(QString::fromStdString(match->getDate().toString())));
        matchesTable->setItem(i, 1, makeCenteredTableItem(isWhite ? QStringLiteral("белые") : QStringLiteral("чёрные")));
        matchesTable->setItem(i, 2, oppItem);
        matchesTable->setItem(i, 3, makeCenteredTableItem(outcome));
        matchesTable->setItem(i, 4, makeCenteredTableItem(reason));
        matchesTable->setItem(i, 5, makeTableItem(tournamentLabel));
    }

    configureFixedTable(matchesTable, {155, 85, 195, 125, 150, 145});

    historyLayout->addWidget(matchesTable, 1);
    subTabs->addTab(historyPage, QStringLiteral("История матчей"));

    auto *profilePage = makeOwned<QWidget>(subTabs);
    auto *profileLayout = makeOwned<QVBoxLayout>(profilePage);
    auto *profileView = makeOwned<QTextEdit>(profilePage);
    profileView->setReadOnly(true);
    profileView->setPlainText(
        QStringLiteral("ФИО: %1\n"
                       "ID: %2\n"
                       "Рейтинг (классика / рапид / блиц): %3 / %4 / %5\n"
                       "Статистика в профиле (В / Н / П): %6 / %7 / %8\n"
                       "Всего партий в базе: %9")
            .arg(QString::fromStdString(player->getFullName()))
            .arg(id)
            .arg(player->getRatings().getClassical())
            .arg(player->getRatings().getRapid())
            .arg(player->getRatings().getBlitz())
            .arg(player->getWins())
            .arg(player->getDraws())
            .arg(player->getLosses())
            .arg(matches.size()));
    profileLayout->addWidget(profileView, 1);
    subTabs->addTab(profilePage, QStringLiteral("Профиль"));

    auto *closeRow = makeManaged<QHBoxLayout>();
    auto *closeBtn = makeOwned<QPushButton>(&dialog, QStringLiteral("Закрыть"));
    closeRow->addStretch();
    closeRow->addWidget(closeBtn);
    mainLayout->addLayout(closeRow);
    connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}

void MainWindow::showPlayerHistory()
{
    showPlayerHistoryForId(selectedId(_playersTab));
}

void MainWindow::deletePlayer()
{
    const int id = selectedId(_playersTab);
    if (id < 0) {
        message(QStringLiteral("Выберите игрока в таблице."));
        return;
    }

    if (!askRuConfirm(this, QStringLiteral("Удаление"),
                      QStringLiteral("Удалить игрока ID %1? При наличии истории он будет перемещён в архив.").arg(id))) {
        return;
    }

    auto player = _club->findPlayerById(id);
    if (_club->removePlayer(id)) {
        const bool movedToArchive = player && player->isArchived();
        logAction(movedToArchive
            ? QStringLiteral("игрок ID=%1 перемещён в архив").arg(id)
            : QStringLiteral("удалён игрок ID=%1").arg(id));
        autoPersist();
        refreshAll();
        statusBar()->showMessage(
            movedToArchive ? QStringLiteral("Перемещено в архив.") : QStringLiteral("Удалено."), 4000);
    } else {
        message(QStringLiteral("Игрок не найден."));
    }
}

void MainWindow::addTournament()
{
    AddTournamentDialog dialog(this);
    prepareSpinAndEditWidgets(&dialog);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    std::shared_ptr<TournamentSystem> system;
    if (dialog.system() == 0) {
        system = std::make_shared<RoundRobinSystem>(1, true);
    } else if (dialog.system() == 1) {
        system = std::make_shared<SwissSystem>(5, true);
    } else {
        system = std::make_shared<KnockoutSystem>(false);
    }

    try {
        const int id = _club->nextEventId();
        _club->addEvent(std::make_shared<Tournament>(
            id, dialog.title().toStdString(),
            static_cast<Tournament::TimeControl>(dialog.timeControl()),
            system, dialog.maxPlayers()));

        logAction(QStringLiteral("добавлен турнир ID=%1, нужно игроков=%2").arg(id).arg(dialog.maxPlayers()));
        autoPersist();
        refreshAll();
        statusBar()->showMessage(
            QStringLiteral("Турнир добавлен, ID %1 (обязательно игроков: %2)").arg(id).arg(dialog.maxPlayers()), 4000);
    } catch (const ChessException &e) {
        QMessageBox::warning(this, QStringLiteral("Ошибка"), e.what());
    }
}

void MainWindow::finishTournament()
{
    const int tournamentId = selectedId(_tournamentsTab);
    if (tournamentId < 0) {
        message(QStringLiteral("Выберите турнир в таблице."));
        return;
    }

    auto tournament = _club->findEventById(tournamentId);
    if (!tournament) {
        message(QStringLiteral("Турнир не найден."));
        return;
    }

    if (_finishedTournaments.contains(tournamentId)) {
        message(QStringLiteral("Состав турнира уже сформирован и зафиксирован."));
        return;
    }

    int enrolledCount = 0;
    for (const auto &player : tournament->getParticipants()) {
        if (player) {
            ++enrolledCount;
        }
    }

    const int requiredCount = tournament->getMaxPlayers();
    if (enrolledCount != requiredCount) {
        QMessageBox::warning(this, QStringLiteral("Неполный состав"),
                             QStringLiteral("Для формирования турнира нужно ровно %1 игроков (сейчас записано %2).")
                                 .arg(requiredCount)
                                 .arg(enrolledCount));
        return;
    }

    if (!askRuConfirm(
            this,
            QStringLiteral("Сформировать турнир"),
            QStringLiteral("Сформировать турнир «%1» (ID %2) с составом участников (%3/%3)?\n"
                           "После формирования изменять состав участников нельзя.")
                .arg(toQString(tournament->getTitle()))
                .arg(tournamentId)
                .arg(requiredCount))) {
        return;
    }

    _finishedTournaments.insert(tournamentId);
    logAction(QStringLiteral("сформирован состав турнира ID=%1").arg(tournamentId));
    autoPersist();
    refreshAll();
    statusBar()->showMessage(QStringLiteral("Турнир ID %1 сформирован.").arg(tournamentId), 4000);
}

void MainWindow::deleteTournament()
{
    const int id = selectedId(_tournamentsTab);
    if (id < 0) {
        message(QStringLiteral("Выберите турнир в таблице."));
        return;
    }

    auto tournament = _club->findEventById(id);
    if (!tournament) {
        message(QStringLiteral("Турнир не найден."));
        return;
    }

    if (isTournamentCompleted(tournament) || tournamentHasPlayedMatches(tournament)) {
        QMessageBox::warning(this, QStringLiteral("Удаление невозможно"),
                             QStringLiteral("Нельзя удалить турнир, в котором уже есть сыгранные партии или который завершён."));
        return;
    }

    if (!askRuConfirm(this, QStringLiteral("Удаление"),
                      QStringLiteral("Удалить турнир ID %1? Сыгранных партий в нём нет.").arg(id))) {
        return;
    }

    if (_club->removeEvent(id)) {
        _finishedTournaments.remove(id);
        eloAppliedTournaments().remove(id);
        logAction(QStringLiteral("удалён турнир ID=%1").arg(id));
        autoPersist();
        refreshAll();
        statusBar()->showMessage(QStringLiteral("Турнир удалён."), 4000);
    } else {
        message(QStringLiteral("Турнир не найден."));
    }
}

void MainWindow::enrollPlayer()
{
    enrollPlayerForId(selectedId(_tournamentsTab));
}

void MainWindow::enrollPlayerForId(int tournamentId)
{
    if (tournamentId < 0) {
        message(QStringLiteral("Выберите турнир в таблице."));
        return;
    }

    if (isTournamentFinished(tournamentId)) {
        message(QStringLiteral("Состав турнира уже сформирован — изменять участников нельзя."));
        return;
    }

    auto tournament = _club->findEventById(tournamentId);
    if (!tournament || tournament->isArchived()) {
        message(QStringLiteral("Турнир не найден или в архиве."));
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Состав участников турнира"));
    dialog.resize(480, 390);

    auto *layout = makeOwned<QVBoxLayout>(&dialog);
    auto *headerLabel = makeOwned<QLabel>(&dialog);
    layout->addWidget(headerLabel);

    auto *currentList = makeOwned<QListWidget>(&dialog);
    layout->addWidget(makeOwned<QLabel>(&dialog, QStringLiteral("Записанные участники:")));
    layout->addWidget(currentList, 1);

    auto *withdrawBtn = makeOwned<QPushButton>(&dialog, QStringLiteral("Снять выбранного"));
    auto *withdrawRow = makeManaged<QHBoxLayout>();
    withdrawRow->addStretch();
    withdrawRow->addWidget(withdrawBtn);
    layout->addLayout(withdrawRow);

    auto *combo = makeOwned<QComboBox>(&dialog);
    layout->addWidget(makeOwned<QLabel>(&dialog, QStringLiteral("Добавить игрока в состав:")));

    auto *addRow = makeManaged<QHBoxLayout>();
    auto *enrollBtn = makeOwned<QPushButton>(&dialog, QStringLiteral("Записать"));
    addRow->addWidget(combo, 1);
    addRow->addWidget(enrollBtn);
    layout->addLayout(addRow);

    auto *closeBtn = makeOwned<QPushButton>(&dialog, QStringLiteral("Закрыть"));
    auto *bottomRow = makeManaged<QHBoxLayout>();
    bottomRow->addStretch();
    bottomRow->addWidget(closeBtn);
    layout->addLayout(bottomRow);

    auto rebuildLists = [this, tournamentId, tournament, headerLabel, currentList, combo, enrollBtn, withdrawBtn]() {
        headerLabel->setText(QStringLiteral("Турнир: %1 (записано %2 из %3 обязательных)")
                                 .arg(toQString(tournament->getTitle()))
                                 .arg(tournament->getParticipants().size())
                                 .arg(tournament->getMaxPlayers()));

        currentList->clear();
        for (const auto &player : tournament->getParticipants()) {
            if (player) {
                const bool archived = isArchivedPlayer(player);
                auto *item = makeOwned<QListWidgetItem>(currentList,
                                                        QStringLiteral("ID %1 · %2%3")
                                                            .arg(player->getId())
                                                            .arg(QString::fromStdString(player->getFullName()))
                                                            .arg(archived ? QStringLiteral(" [архив]") : QString()));
                item->setData(Qt::UserRole, player->getId());
                if (archived) {
                    item->setForeground(QColor(QStringLiteral("#8e8a9c")));
                }
            }
        }
        if (currentList->count() > 0) {
            currentList->setCurrentRow(0);
        }

        combo->clear();
        for (const auto &player : _club->getPlayers()) {
            if (!player || player->isArchived()) {
                continue;
            }
            const auto &participants = tournament->getParticipants();
            const bool already = std::ranges::any_of(participants, [&player](const auto &p) {
                return p && p->getId() == player->getId();
            });
            if (!already) {
                combo->addItem(QStringLiteral("ID %1 · %2 (рейтинг %3)")
                                   .arg(player->getId())
                                   .arg(QString::fromStdString(player->getFullName()))
                                   .arg(player->getRatings().getClassical()),
                               player->getId());
            }
        }

        const bool locked = isTournamentFinished(tournamentId);
        const bool hasSpace = static_cast<int>(tournament->getParticipants().size()) < tournament->getMaxPlayers();
        enrollBtn->setEnabled(!locked && combo->count() > 0 && hasSpace);
        withdrawBtn->setEnabled(!locked && currentList->currentItem() != nullptr);
    };

    rebuildLists();

    connect(enrollBtn, &QPushButton::clicked, &dialog, [this, &dialog, tournamentId, combo, rebuildLists]() {
        if (isTournamentFinished(tournamentId) || combo->count() == 0) {
            return;
        }
        const int playerId = combo->currentData().toInt();
        if (_club->tournamentsService().enrollPlayer(tournamentId, playerId)) {
            logAction(QStringLiteral("запись игрока %1 на турнир %2").arg(playerId).arg(tournamentId));
            autoPersist();
            refreshAll();
            rebuildLists();
            statusBar()->showMessage(QStringLiteral("Игрок ID %1 записан.").arg(playerId), 4000);
        } else {
            QMessageBox::warning(&dialog, QStringLiteral("Запись на турнир"),
                                 QStringLiteral("Не удалось: достигнуто обязательное число участников или игрок уже записан."));
        }
    });

    connect(withdrawBtn, &QPushButton::clicked, &dialog, [this, tournamentId, currentList, rebuildLists]() {
        if (isTournamentFinished(tournamentId) || !currentList->currentItem()) {
            return;
        }
        const int playerId = currentList->currentItem()->data(Qt::UserRole).toInt();
        if (_club->tournamentsService().withdrawPlayer(tournamentId, playerId)) {
            logAction(QStringLiteral("снятие игрока %1 с турнира %2").arg(playerId).arg(tournamentId));
            autoPersist();
            refreshAll();
            rebuildLists();
            statusBar()->showMessage(QStringLiteral("Игрок снят."), 4000);
        }
    });

    connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
}

void MainWindow::showTournamentInfo()
{
    const int tournamentId = selectedId(_tournamentsTab);
    if (tournamentId < 0) {
        message(QStringLiteral("Выберите турнир в таблице."));
        return;
    }

    auto tournament = _club->findEventById(tournamentId);
    if (!tournament) {
        message(QStringLiteral("Турнир не найден."));
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Турнир: %1").arg(toQString(tournament->getTitle())));
    dialog.resize(1180, 640);

    auto *mainLayout = makeOwned<QVBoxLayout>(&dialog);
    auto *summaryLabel = makeOwned<QLabel>(&dialog);
    mainLayout->addWidget(summaryLabel);

    auto *subTabs = makeOwned<QTabWidget>(&dialog);
    mainLayout->addWidget(subTabs, 1);

    auto *resultsPage = makeOwned<QWidget>(subTabs);
    auto *resultsLayout = makeOwned<QVBoxLayout>(resultsPage);
    auto *standingsTable = makeOwned<QTableWidget>(resultsPage);
    standingsTable->setColumnCount(5);
    standingsTable->setHorizontalHeaderLabels({
        QStringLiteral("Место"), QStringLiteral("Шахматист"), QStringLiteral("Рейтинг"),
        QStringLiteral("Очки"), QStringLiteral("В / Н / П")
    });
    standingsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    standingsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    standingsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    standingsTable->verticalHeader()->setVisible(false);
    resultsLayout->addWidget(standingsTable);
    subTabs->addTab(resultsPage, QStringLiteral("Результаты"));

    auto *matchesPage = makeOwned<QWidget>(subTabs);
    auto *matchesLayout = makeOwned<QVBoxLayout>(matchesPage);
    auto *matchesTable = makeOwned<QTableWidget>(matchesPage);
    matchesTable->setColumnCount(7);
    matchesTable->setHorizontalHeaderLabels({
        QStringLiteral("ID"), QStringLiteral("Дата"), QStringLiteral("Белые"),
        QStringLiteral("Чёрные"), QStringLiteral("Статус"), QStringLiteral("Результат"),
        QStringLiteral("Причина")
    });
    matchesTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    matchesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    matchesTable->setSelectionMode(QAbstractItemView::SingleSelection);
    matchesTable->verticalHeader()->setVisible(false);
    matchesLayout->addWidget(matchesTable, 1);

    auto *matchesBtnRow = makeManaged<QHBoxLayout>();
    auto *drawBtn = makeOwned<QPushButton>(matchesPage, QStringLiteral("Жеребьёвка"));
    matchesBtnRow->addWidget(drawBtn);
    matchesBtnRow->addStretch();
    matchesLayout->addLayout(matchesBtnRow);
    subTabs->addTab(matchesPage, QStringLiteral("Партии"));

    auto *bracketPage = makeOwned<QWidget>(subTabs);
    auto *bracketOuter = makeOwned<QVBoxLayout>(bracketPage);
    auto *bracketScroll = makeOwned<QScrollArea>(bracketPage);
    bracketScroll->setWidgetResizable(true);
    bracketScroll->setFrameShape(QFrame::NoFrame);
    bracketScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    bracketScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    auto *bracketCanvas = makeManaged<QWidget>();
    auto *bracketColumnsLayout = makeManaged<QHBoxLayout>(bracketCanvas);
    bracketColumnsLayout->setSpacing(22);
    bracketColumnsLayout->setContentsMargins(10, 10, 10, 10);
    bracketScroll->setWidget(bracketCanvas);
    bracketOuter->addWidget(bracketScroll, 1);
    subTabs->addTab(bracketPage, QStringLiteral("Сетка"));

    auto *playersPage = makeOwned<QWidget>(subTabs);
    auto *playersLayout = makeOwned<QVBoxLayout>(playersPage);
    auto *playersTable = makeOwned<QTableWidget>(playersPage);
    playersTable->setColumnCount(3);
    playersTable->setHorizontalHeaderLabels({
        QStringLiteral("ID"), QStringLiteral("ФИО"), QStringLiteral("Рейтинг (классика)")
    });
    playersTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    playersTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    playersTable->setSelectionMode(QAbstractItemView::SingleSelection);
    playersTable->verticalHeader()->setVisible(false);
    playersLayout->addWidget(playersTable, 1);

    auto *playersBtnRow = makeManaged<QHBoxLayout>();
    auto *managePlayersBtn = makeOwned<QPushButton>(playersPage, QStringLiteral("Состав участников..."));
    auto *formRosterBtn = makeOwned<QPushButton>(playersPage, QStringLiteral("Сформировать"));
    playersBtnRow->addWidget(managePlayersBtn);
    playersBtnRow->addWidget(formRosterBtn);
    playersBtnRow->addStretch();
    playersLayout->addLayout(playersBtnRow);
    subTabs->addTab(playersPage, QStringLiteral("Шахматисты"));

    auto reloadTournamentView = [this, &dialog, tournamentId, tournament, summaryLabel,
                               standingsTable, matchesTable, bracketCanvas, bracketColumnsLayout,
                               playersTable, managePlayersBtn, formRosterBtn, drawBtn]() {
        const auto &tMatches = tournament->getMatches();
        int totalMatches = 0;
        int playedCount = 0;
        int unplayedCount = 0;
        for (const auto &m : tMatches) {
            if (!m) continue;
            ++totalMatches;
            if (m->getResult().isPlayed()) {
                ++playedCount;
            } else {
                ++unplayedCount;
            }
        }

        int enrolledPlayersCount = 0;
        for (const auto &player : tournament->getParticipants()) {
            if (player) {
                ++enrolledPlayersCount;
            }
        }

        const int requiredPlayersCount = tournament->getMaxPlayers();
        const bool rosterComplete = (enrolledPlayersCount == requiredPlayersCount) && (requiredPlayersCount >= 2);
        const bool formed = isTournamentFinished(tournamentId);
        const bool completed = isTournamentCompleted(tournament);

        const QString phaseText = completed
            ? QStringLiteral("Завершён (%1/%2 партий сыграно)").arg(playedCount).arg(totalMatches)
            : (formed
                ? QStringLiteral("Сформирован (%1/%2 партий сыграно)").arg(playedCount).arg(totalMatches)
                : QStringLiteral("Набор состава (%1/%2 игроков)").arg(enrolledPlayersCount).arg(requiredPlayersCount));

        managePlayersBtn->setEnabled(!formed);
        formRosterBtn->setEnabled(!formed && rosterComplete);
        drawBtn->setEnabled(formed && !completed && enrolledPlayersCount >= 2 && unplayedCount == 0);

        summaryLabel->setText(
            QStringLiteral("<b>%1</b> (ID %2) · Контроль: %3 · Система: %4 · Участники: %5/%6 · Статус: <b>%7</b>")
                .arg(toQString(tournament->getTitle()))
                .arg(tournament->getId())
                .arg(timeControlName(tournament->getTimeControl()))
                .arg(systemNameDisplay(tournament))
                .arg(enrolledPlayersCount)
                .arg(requiredPlayersCount)
                .arg(phaseText));

        const auto standings = tournament->getStandings(true);
        standingsTable->setRowCount(static_cast<int>(standings.size()));
        for (int i = 0; i < static_cast<int>(standings.size()); ++i) {
            const auto &entry = standings[static_cast<size_t>(i)];
            const bool archived = isArchivedPlayer(entry.player);
            const int rating = entry.player ? entry.player->getRatings().getClassical() : 0;
            const QString name = playerNameOrDash(entry.player)
                + (archived ? QStringLiteral(" [архив]") : QString());

            auto *posItem = makeCenteredTableItem(QStringLiteral("#%1").arg(i + 1));
            posItem->setData(Qt::UserRole, entry.player ? entry.player->getId() : -1);

            auto *nameItem = makeTableItem(name);
            styleArchivedItem(nameItem, archived);

            standingsTable->setItem(i, 0, posItem);
            standingsTable->setItem(i, 1, nameItem);
            standingsTable->setItem(i, 2, makeCenteredTableItem(QString::number(rating)));
            standingsTable->setItem(i, 3, makeCenteredTableItem(QString::number(entry.points)));
            standingsTable->setItem(i, 4, makeCenteredTableItem(
                                              QStringLiteral("%1 / %2 / %3")
                                                  .arg(entry.wins)
                                                  .arg(entry.draws)
                                                  .arg(entry.losses)));
        }
        configureFixedTable(standingsTable, {80, 290, 110, 90, 120});

        matchesTable->setRowCount(totalMatches);
        int matchRow = 0;
        for (const auto &m : tMatches) {
            if (!m) continue;

            const bool whiteArchived = isArchivedPlayer(m->getWhitePlayer());
            const bool blackArchived = isArchivedPlayer(m->getBlackPlayer());
            const QString whiteName = playerNameOrDash(m->getWhitePlayer())
                + (whiteArchived ? QStringLiteral(" [архив]") : QString());
            const QString blackName = playerNameOrDash(m->getBlackPlayer())
                + (blackArchived ? QStringLiteral(" [архив]") : QString());
            const QString stStr = matchStatusLabel(*m);
            const QString resStr = matchResultLabel(*m);
            const QString reasonStr = matchReasonLabel(*m);

            auto *idItem = makeCenteredTableItem(QString::number(m->getId()));
            idItem->setData(Qt::UserRole, m->getId());

            auto *whiteItem = makeTableItem(whiteName);
            styleArchivedItem(whiteItem, whiteArchived);

            auto *blackItem = makeTableItem(blackName);
            styleArchivedItem(blackItem, blackArchived);

            matchesTable->setItem(matchRow, 0, idItem);
            matchesTable->setItem(matchRow, 1, makeCenteredTableItem(QString::fromStdString(m->getDate().toString())));
            matchesTable->setItem(matchRow, 2, whiteItem);
            matchesTable->setItem(matchRow, 3, blackItem);
            matchesTable->setItem(matchRow, 4, makeCenteredTableItem(stStr));
            matchesTable->setItem(matchRow, 5, makeCenteredTableItem(resStr));
            matchesTable->setItem(matchRow, 6, makeCenteredTableItem(reasonStr));
            ++matchRow;
        }
        if (totalMatches > 0 && matchesTable->currentRow() < 0) {
            matchesTable->setCurrentCell(0, 0);
        }
        configureFixedTable(matchesTable, {55, 150, 175, 175, 110, 145, 145});

        QLayoutItem *child = nullptr;
        while ((child = bracketColumnsLayout->takeAt(0)) != nullptr) {
            if (child->widget()) {
                child->widget()->deleteLater();
            }
            delete child;
        }

        QVector<std::shared_ptr<Match>> validMatches;
        for (const auto &m : tMatches) {
            if (m) {
                validMatches.push_back(m);
            }
        }

        if (validMatches.isEmpty()) {
            auto *emptyLbl = makeOwned<QLabel>(bracketCanvas,
                QStringLiteral("Партии текущего тура ещё не созданы. Сформируйте полный состав и нажмите «Жеребьёвка»."));
            bracketColumnsLayout->addWidget(emptyLbl);
        } else {
            const auto stages = splitTournamentStages(tournament, validMatches);

            auto stageTitle = [&stages, tournament](int rIdx) {
                const QString sysName = (tournament && tournament->getSystem())
                    ? QString::fromStdString(tournament->getSystem()->getName()).toLower()
                    : QString();
                if (const bool isKnockout = sysName.contains(QStringLiteral("knockout"))
                    || sysName.contains(QStringLiteral("олимп"))
                    || sysName.contains(QStringLiteral("плей-офф"))
                    || sysName.contains(QStringLiteral("выбыван")); isKnockout) {
                    const int n = static_cast<int>(stages[rIdx].size());
                    if (n == 1 && stages.size() > 1) return QStringLiteral("Финал");
                    if (n == 2) return QStringLiteral("1/2 финала");
                    if (n == 4) return QStringLiteral("1/4 финала");
                    if (n == 8) return QStringLiteral("1/8 финала");
                    return QStringLiteral("Ступень %1").arg(rIdx + 1);
                }
                return QStringLiteral("Тур %1").arg(rIdx + 1);
            };

            for (int rIdx = 0; rIdx < stages.size(); ++rIdx) {
                const bool isCurrentStage = (rIdx == stages.size() - 1);
                const QString currentStageName = stageTitle(rIdx);

                auto *colWidget = makeOwned<QWidget>(bracketCanvas);
                colWidget->setMinimumWidth(290);
                auto *colLayout = makeOwned<QVBoxLayout>(colWidget);
                colLayout->setSpacing(12);
                colLayout->setContentsMargins(4, 4, 4, 4);

                auto *colTitle = makeOwned<QLabel>(colWidget,
                    QStringLiteral("<span style='font-size:15px; font-weight:700; color:#f2f1f7;'>%1%2</span>")
                        .arg(currentStageName)
                        .arg(isCurrentStage ? QStringLiteral(" · текущий") : QString()));
                colLayout->addWidget(colTitle);

                for (const auto &m : stages[rIdx]) {
                    const int mid = m->getId();
                    const bool whiteArchived = isArchivedPlayer(m->getWhitePlayer());
                    const bool blackArchived = isArchivedPlayer(m->getBlackPlayer());
                    const QString wName = playerNameOrDash(m->getWhitePlayer())
                        + (whiteArchived ? QStringLiteral(" [архив]") : QString());
                    const QString bName = playerNameOrDash(m->getBlackPlayer())
                        + (blackArchived ? QStringLiteral(" [архив]") : QString());
                    const QString dateStr = QString::fromStdString(m->getDate().toString());
                    const bool played = m->getResult().isPlayed();
                    const bool past = isMatchInPast(*m);
                    const QString statusShort = played
                        ? formattedResultWithReason(m->getResult())
                        : (past ? QStringLiteral("Прошло · только просмотр")
                                : QStringLiteral("Не сыграна · нажмите для игры"));

                    auto *cardBtn = makeOwned<QPushButton>(colWidget);
                    cardBtn->setFixedSize(280, 112);
                    cardBtn->setCursor(Qt::PointingHandCursor);
                    cardBtn->setText(
                        QStringLiteral("#%1\nБ: %2\nЧ: %3\n%4").arg(mid).arg(wName, bName, statusShort));
                    cardBtn->setToolTip(
                        QStringLiteral("<b>Партия #%1</b> (%2)<br>"
                                       "<b>Белые:</b> %3<br>"
                                       "<b>Чёрные:</b> %4<br>"
                                       "<b>Дата:</b> %5<br>"
                                       "<b>Статус:</b> %6")
                            .arg(mid).arg(currentStageName).arg(wName, bName, dateStr, statusShort));
                    cardBtn->setStyleSheet(played || past
                        ? QStringLiteral("QPushButton { background-color: #967395; color: #ffffff; border: 1px solid #b592b4; "
                                         "border-radius: 12px; padding: 10px 14px; text-align: left; font-weight: 500; }"
                                         "QPushButton:hover { background-color: #ab86aa; }")
                        : QStringLiteral("QPushButton { background-color: #8f6e8e; color: #f9f8fc; border: 1px solid #a988a8; "
                                         "border-radius: 12px; padding: 10px 14px; text-align: left; font-weight: 500; }"
                                         "QPushButton:hover { background-color: #a380a2; }"));

                    connect(cardBtn, &QPushButton::clicked, this, [this, &dialog, tournamentId, mid]() {
                        openTournamentMatch(&dialog, tournamentId, mid);
                        QMetaObject::invokeMethod(&dialog, [&dialog]() {
                            dialog.update();
                        }, Qt::QueuedConnection);
                    });

                    colLayout->addWidget(cardBtn);
                }

                colLayout->addStretch();
                bracketColumnsLayout->addWidget(colWidget);
            }
            bracketColumnsLayout->addStretch();
        }

        playersTable->setRowCount(enrolledPlayersCount);
        int playerRow = 0;
        for (const auto &player : tournament->getParticipants()) {
            if (!player) continue;

            const bool archived = isArchivedPlayer(player);
            const int rating = player->getRatings().getClassical();

            auto *idItem = makeCenteredTableItem(QString::number(player->getId()));
            idItem->setData(Qt::UserRole, player->getId());

            auto *nameItem = makeTableItem(
                QString::fromStdString(player->getFullName()) + (archived ? QStringLiteral(" [архив]") : QString()));
            styleArchivedItem(nameItem, archived);

            playersTable->setItem(playerRow, 0, idItem);
            playersTable->setItem(playerRow, 1, nameItem);
            playersTable->setItem(playerRow, 2, makeCenteredTableItem(QString::number(rating)));
            ++playerRow;
        }
        configureFixedTable(playersTable, {75, 330, 165});
    };

    reloadTournamentView();

    connect(drawBtn, &QPushButton::clicked, &dialog, [this, &dialog, tournamentId, tournament, reloadTournamentView]() {
        if (!isTournamentFinished(tournamentId)) {
            QMessageBox::information(&dialog, QStringLiteral("Состав не сформирован"),
                                     QStringLiteral("Сначала наберите обязательное число участников и нажмите «Сформировать»."));
            return;
        }

        if (isTournamentCompleted(tournament)) {
            QMessageBox::information(&dialog, QStringLiteral("Турнир завершён"),
                                     QStringLiteral("Все партии турнира уже сыграны, жеребьёвка больше не требуется."));
            reloadTournamentView();
            return;
        }

        for (const auto &m : tournament->getMatches()) {
            if (m && !m->getResult().isPlayed()) {
                QMessageBox::information(&dialog, QStringLiteral("Текущий тур не завершён"),
                                         QStringLiteral("Сначала завершите все несыгранные партии текущего тура."));
                return;
            }
        }

        const auto pairs = generateDrawPairs(tournament);
        if (pairs.isEmpty()) {
            QMessageBox::information(&dialog, QStringLiteral("Жеребьёвка"),
                                     QStringLiteral("Новых пар для следующего тура нет (турнир завершён)."));
            reloadTournamentView();
            return;
        }

        int createdCount = 0;

        for (const auto &pair : pairs) {
            const int wId = pair.first;
            const int bId = pair.second;
            if (wId <= 0 || bId <= 0 || wId == bId) {
                continue;
            }
            if (!_club->findPlayerById(wId) || !_club->findPlayerById(bId)) {
                continue;
            }

            DateTime dt(1, 1, 2026, 15, 0, 0);
            if (!findNextFreeTournamentSlot(*_club, wId, bId, tournament->getTimeControl(), dt)) {
                continue;
            }

            const int newMatchId = _club->nextMatchId();
            if (_club->matchesService().createMatchInTournament(newMatchId, tournamentId, wId, bId, dt)) {
                if (auto created = _club->findMatchById(newMatchId)) {
                    created->setTournamentId(tournamentId);
                }
                ++createdCount;
            }
        }

        if (createdCount > 0) {
            logAction(QStringLiteral("автожеребьёвка тура турнира ID=%1: создано партий %2")
                          .arg(tournamentId).arg(createdCount));
            autoPersist();
            refreshAll();
            reloadTournamentView();
            QMessageBox::information(&dialog, QStringLiteral("Жеребьёвка завершена"),
                                     QStringLiteral("Создано партий текущего тура: %1 (подобрано свободное время).")
                                         .arg(createdCount));
        } else {
            QMessageBox::warning(&dialog, QStringLiteral("Жеребьёвка"),
                                 QStringLiteral("Не удалось подобрать свободное время для партий текущего тура."));
        }
    });

    connect(matchesTable, &QTableWidget::doubleClicked, &dialog, [this, &dialog, tournamentId, matchesTable, reloadTournamentView](const QModelIndex &index) {
        if (!index.isValid() || !matchesTable->item(index.row(), 0)) {
            return;
        }
        const int matchId = matchesTable->item(index.row(), 0)->data(Qt::UserRole).toInt();
        openTournamentMatch(&dialog, tournamentId, matchId);
        reloadTournamentView();
    });

    connect(managePlayersBtn, &QPushButton::clicked, &dialog, [this, tournamentId, reloadTournamentView]() {
        enrollPlayerForId(tournamentId);
        reloadTournamentView();
    });

    connect(formRosterBtn, &QPushButton::clicked, &dialog, [this, &dialog, tournamentId, tournament, reloadTournamentView]() {
        if (isTournamentFinished(tournamentId)) {
            return;
        }
        int enrolled = 0;
        for (const auto &player : tournament->getParticipants()) {
            if (player) {
                ++enrolled;
            }
        }
        const int required = tournament->getMaxPlayers();
        if (enrolled != required || required < 2) {
            QMessageBox::warning(&dialog, QStringLiteral("Неполный состав"),
                                 QStringLiteral("Для формирования турнира нужно записать ровно %1 игроков (сейчас %2).")
                                     .arg(required).arg(enrolled));
            return;
        }
        if (!askRuConfirm(
                &dialog,
                QStringLiteral("Сформировать турнир"),
                QStringLiteral("Сформировать турнир «%1» (ID %2) с составом участников (%3/%3)?\n"
                               "После формирования изменять состав участников нельзя.")
                    .arg(toQString(tournament->getTitle())).arg(tournamentId).arg(required))) {
            return;
        }

        _finishedTournaments.insert(tournamentId);
        logAction(QStringLiteral("сформирован состав турнира ID=%1").arg(tournamentId));
        autoPersist();
        refreshAll();
        reloadTournamentView();
        statusBar()->showMessage(QStringLiteral("Турнир ID %1 сформирован.").arg(tournamentId), 4000);
    });

    auto *closeRow = makeManaged<QHBoxLayout>();
    auto *closeBtn = makeOwned<QPushButton>(&dialog, QStringLiteral("Закрыть"));
    closeRow->addStretch();
    closeRow->addWidget(closeBtn);
    mainLayout->addLayout(closeRow);
    connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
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
    ensureMatchHasReason(match);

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

void MainWindow::makeReport()
{
    if (_tabs) {
        for (int i = 0; i < _tabs->count(); ++i) {
            if (_tabs->tabText(i) == QStringLiteral("Отчёт")) {
                _tabs->setCurrentIndex(i);
                return;
            }
        }
    }
}

void MainWindow::viewLog()
{
    if (_tabs) {
        for (int i = 0; i < _tabs->count(); ++i) {
            if (_tabs->tabText(i) == QStringLiteral("Логи")) {
                _tabs->setCurrentIndex(i);
                return;
            }
        }
    }
}