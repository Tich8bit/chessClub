#include "mainWindow.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QCloseEvent>
#include <QComboBox>
#include <QDate>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLineEdit>
#include <QMap>
#include <QMessageBox>
#include <QModelIndex>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableView>
#include <QVBoxLayout>
#include <QVector>
#include <QWidget>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>

#include "analytics.h"
#include "chesTableModel.h"
#include "chessClub.h"
#include "exceptions/exception.h"
#include "files.h"
#include "gameDialog.h"
#include "mainWindowCalendar.h"
#include "mainWindowExtraTabs.h"
#include "mainWindowMatches.h"
#include "mainWindowPlayers.h"
#include "mainWindowTournaments.h"
#include "mainWindowUiHelpers.h"
#include "match.h"
#include "player.h"
#include "scheduleValidator.h"
#include "tournament.h"
#include "tournamentDraw.h"

namespace {

using main_window_calendar::mondayOfWeek;
using main_window_ui::configureFixedTable;
using main_window_ui::isMatchInPast;
using main_window_ui::makeManaged;
using main_window_ui::makeOwned;

constexpr auto STATE_FILE  = "club.txt";
constexpr auto LOG_FILE    = "journal.log";
constexpr auto REPORT_FILE = "report.txt";

QMap<int, Tournament::TimeControl> &standaloneMatchControls()
{
    static QMap<int, Tournament::TimeControl> map;
    return map;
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

void attachSideActions(QWidget *page, QTableView *view, const QVector<QPushButton *> &buttons)
{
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
}

void addParticipantIfMissing(const chessClub &club, const std::shared_ptr<Tournament> &tournament, int playerId)
{
    if (playerId <= 0) {
        return;
    }
    const auto &participants = tournament->getParticipants();
    const bool exists = std::ranges::any_of(participants, [playerId](const auto &p) {
        return p && p->getId() == playerId;
    });
    if (!exists && static_cast<int>(participants.size()) < tournament->getMaxPlayers()) {
        if (auto player = club.findPlayerById(playerId)) {
            *tournament += player;
        }
    }
}

void restoreArchivedPlayerAction(MainWindow &window, const chessClub &club, int playerId)
{
    if (playerId < 0) {
        QMessageBox::information(&window, QStringLiteral("chessClub"),
                               QStringLiteral("Выберите игрока в таблице."));
        return;
    }
    const auto player = club.findPlayerById(playerId);
    if (!player) {
        QMessageBox::information(&window, QStringLiteral("chessClub"),
                               QStringLiteral("Игрок не найден."));
        return;
    }
    if (!player->isArchived()) {
        QMessageBox::warning(&window, QStringLiteral("Восстановление невозможно"),
                             QStringLiteral("Нельзя восстановить активного игрока."));
        return;
    }
    if (!window.restoreArchivedPlayer(playerId)) {
        QMessageBox::warning(&window, QStringLiteral("Восстановление невозможно"),
                             QStringLiteral("Не удалось восстановить игрока из архива."));
    }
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

    auto *loadButton = box.addButton(QStringLiteral("Загрузить club.txt"), QMessageBox::AcceptRole);
    const auto *newButton = box.addButton(QStringLiteral("Новый клуб"), QMessageBox::ActionRole);
    auto *exitButton = box.addButton(QStringLiteral("Выход"), QMessageBox::RejectRole);
    box.setEscapeButton(exitButton);
    box.setDefaultButton(loadButton);
    box.exec();

    const QAbstractButton *clicked = box.clickedButton();
    if (clicked == loadButton) {
        return 1;
    }
    if (clicked == newButton) {
        return 0;
    }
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
        const QString msg = QStringLiteral("Обнаружен конфликт расписания при загрузке: %1").arg(first.reason);
        const QByteArray bytes = msg.toUtf8();
        std::fwrite("SCHEDULE CONFLICT ON LOAD: ", 1, 28, stderr);
        std::fwrite(bytes.constData(), 1, static_cast<size_t>(bytes.size()), stderr);
        std::fwrite("\n", 1, 1, stderr);
        std::fflush(stderr);

        QMessageBox box;
        box.setIcon(QMessageBox::Warning);
        box.setWindowTitle(QStringLiteral("Конфликт расписания"));
        box.setText(QStringLiteral("%1\n\nПриложение загружено — проверьте расписание и сохраните изменения.")
                        .arg(first.reason));
        box.exec();
    }
}

void MainWindow::syncLoadedTournamentState()
{
    if (!_club) {
        return;
    }
    populateTournamentParticipantsFromMatches();
    for (const auto &m : _club->getMatches()) {
        if (m && m->getTournamentId() > 0) {
            _finishedTournaments.insert(m->getTournamentId());
        }
    }
    for (const auto &tournament : _club->getEvents()) {
        if (tournament && tournament_draw::isTournamentCompleted(tournament)) {
            tournament_draw::eloAppliedTournaments().insert(tournament->getId());
        }
    }
}

void MainWindow::applyStartup(int mode)
{
    _finishedTournaments.clear();
    tournament_draw::eloAppliedTournaments().clear();
    standaloneMatchControls().clear();

    if (mode == 1 && _club) {
        try {
            auto loaded = std::make_unique<chessClub>(std::string(_club->getName()));
            StorageManager::loadState(filePath(STATE_FILE).toStdString(), *loaded);
            _club = std::move(loaded);
            validateNoTimeConflictsInClubOrCrash();
            syncLoadedTournamentState();
            _dirty = false;
        } catch (const ChessException &e) {
            QMessageBox::warning(this, QStringLiteral("Загрузка"), e.what());
        }
    }

    refreshAll();
}

void MainWindow::populateTournamentParticipantsFromMatches() const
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

        const int whiteId = match->getWhitePlayer() ? match->getWhitePlayer()->getId() : -1;
        const int blackId = match->getBlackPlayer() ? match->getBlackPlayer()->getId() : -1;
        addParticipantIfMissing(*_club, tournament, whiteId);
        addParticipantIfMissing(*_club, tournament, blackId);
    }
}

void MainWindow::autoPersist()
{
    _dirty = true;
    if (_club && _tabs) {
        main_window_extra_tabs::refreshExtraTabs(*this, _club.get(), *_tabs);
    }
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

QWidget *MainWindow::buildPlayersTabWidget()
{
    auto *page = buildTableTab(_playersTab, main_window_players::playerHeaders());
    configureFixedTable(_playersTab.view, {65, 280, 105, 105, 105, 65, 65, 65, 110});

    auto *add = makeOwned<QPushButton>(page, QStringLiteral("Добавить"));
    auto *edit = makeOwned<QPushButton>(page, QStringLiteral("Редактировать"));
    auto *remove = makeOwned<QPushButton>(page, QStringLiteral("Удалить"));
    auto *restore = makeOwned<QPushButton>(page, QStringLiteral("Восстановить"));
    attachSideActions(page, _playersTab.view, {add, edit, remove, restore});

    connect(add, &QPushButton::clicked, this, [this]() {
        if (_club) {
            main_window_players::addPlayer(*this, *_club);
        }
    });
    connect(edit, &QPushButton::clicked, this, [this]() {
        if (_club) {
            main_window_players::editPlayer(*this, *_club, selectedId(_playersTab));
        }
    });
    connect(remove, &QPushButton::clicked, this, [this]() {
        if (_club) {
            main_window_players::deletePlayer(*this, *_club, selectedId(_playersTab));
        }
    });
    connect(restore, &QPushButton::clicked, this, [this]() {
        if (_club) {
            restoreArchivedPlayerAction(*this, *_club, selectedId(_playersTab));
        }
    });
    connect(_playersTab.view, &QTableView::doubleClicked, this, [this](const QModelIndex &) {
        if (_club) {
            main_window_players::showPlayerHistory(*this, *_club, selectedId(_playersTab));
        }
    });

    return page;
}

QWidget *MainWindow::buildTournamentsTabWidget()
{
    auto *page = buildTableTab(_tournamentsTab, main_window_tournaments::tournamentHeaders());
    configureFixedTable(_tournamentsTab.view, {65, 260, 115, 200, 105, 115, 85, 135});

    auto *add = makeOwned<QPushButton>(page, QStringLiteral("Добавить"));
    auto *edit = makeOwned<QPushButton>(page, QStringLiteral("Редактировать"));
    auto *remove = makeOwned<QPushButton>(page, QStringLiteral("Удалить"));
    attachSideActions(page, _tournamentsTab.view, {add, edit, remove});

    connect(add, &QPushButton::clicked, this, [this]() {
        if (_club) {
            main_window_tournaments::addTournament(*this, *_club);
        }
    });
    connect(edit, &QPushButton::clicked, this, [this]() {
        if (_club) {
            main_window_tournaments::editTournamentTitle(*this, *_club, selectedId(_tournamentsTab));
        }
    });
    connect(remove, &QPushButton::clicked, this, [this]() {
        if (_club) {
            main_window_tournaments::deleteTournament(
                *this, *_club, _finishedTournaments, selectedId(_tournamentsTab));
        }
    });
    connect(_tournamentsTab.view, &QTableView::doubleClicked, this, [this](const QModelIndex &) {
        if (_club) {
            main_window_tournaments::showTournamentInfo(
                *this, *_club, _finishedTournaments, selectedId(_tournamentsTab));
        }
    });

    return page;
}

QWidget *MainWindow::buildMatchesTabWidget()
{
    auto *page = buildTableTab(
        _matchesTab,
        {QStringLiteral("ID"), QStringLiteral("Белые"), QStringLiteral("Чёрные"),
         QStringLiteral("Дата"), QStringLiteral("Контроль"), QStringLiteral("Статус"),
         QStringLiteral("Результат"), QStringLiteral("Причина"), QStringLiteral("Турнир")},
        true);
    configureFixedTable(_matchesTab.view, {65, 195, 195, 160, 105, 115, 145, 140, 85});

    auto *add = makeOwned<QPushButton>(page, QStringLiteral("Добавить"));
    auto *remove = makeOwned<QPushButton>(page, QStringLiteral("Удалить"));
    auto *saveProto = makeOwned<QPushButton>(page, QStringLiteral("Сохранить протокол"));
    attachSideActions(page, _matchesTab.view, {add, remove, saveProto});

    connect(add, &QPushButton::clicked, this, [this]() {
        if (_club) {
            main_window_matches::addMatch(*this, *_club, standaloneMatchControls());
        }
    });
    connect(remove, &QPushButton::clicked, this, [this]() {
        if (_club) {
            main_window_matches::deleteMatch(*this, *_club, _matchesTab, standaloneMatchControls());
        }
    });
    connect(saveProto, &QPushButton::clicked, this, [this]() {
        if (_club) {
            main_window_matches::saveMatchProtocolAction(*this, *_club, _matchesTab);
        }
    });
    connect(_matchesTab.view, &QTableView::doubleClicked, this, [this](const QModelIndex &) {
        if (_club) {
            main_window_matches::playMatch(*this, *_club, _matchesTab, standaloneMatchControls());
        }
    });

    return page;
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

    _tabs->addTab(buildPlayersTabWidget(), QStringLiteral("Игроки"));
    _tabs->addTab(buildTournamentsTabWidget(), QStringLiteral("Турниры"));
    _tabs->addTab(buildMatchesTabWidget(), QStringLiteral("Матчи"));

    _calendarPage = buildCalendarTab();
    _tabs->addTab(_calendarPage, QStringLiteral("Календарь"));

    main_window_extra_tabs::appendExtraTabs(*this, _club.get(), *_tabs);

    connect(_tabs, &QTabWidget::currentChanged, this, [this](int) {
        refreshAll();
    });
}

QWidget *MainWindow::buildTableTab(Tab &tab, [[maybe_unused]] const QStringList &headers, bool withMatchStatusFilter)
{
    tab.model = makeOwned<ChessTableModel>(this);
    tab.proxy = makeOwned<QSortFilterProxyModel>(this);
    tab.proxy->setSourceModel(tab.model);
    tab.proxy->setSortRole(
#if defined(__cpp_lib_to_underlying) && __cpp_lib_to_underlying >= 202102L
        std::to_underlying(ChessTableModel::Roles::SortRole)
#else
        static_cast<int>(ChessTableModel::Roles::SortRole)
#endif
    );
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
    tab.view->setCornerButtonEnabled(false);
    tab.view->horizontalHeader()->setStretchLastSection(false);
    tab.view->horizontalHeader()->setSectionsMovable(false);
    tab.view->horizontalHeader()->setMinimumHeight(32);
    tab.view->horizontalHeader()->setStyleSheet(QStringLiteral("QHeaderView::section { background: #454858; color: #f2f1f7; padding: 4px; border: 1px solid #585c70; }"));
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

void MainWindow::openTournamentMatch(QWidget *parent, int tournamentId, int matchId)
{
    if (_club) {
        main_window_tournaments::openTournamentMatch(*this, *_club, parent, tournamentId, matchId);
    }
}

void MainWindow::openStandaloneMatch(int matchId, Tournament::TimeControl control)
{
    const auto match = _club ? _club->findMatchById(matchId) : nullptr;
    const bool readOnly = match && isMatchInPast(*match);
    GameDialog dlg(_club.get(), matchId, control, this, readOnly);
    dlg.exec();
    autoPersist();
    refreshAll();
}

bool MainWindow::restoreArchivedPlayer(int playerId)
{
    if (!_club || playerId <= 0 || !ClubAnalytics::unarchivePlayer(*_club, playerId)) {
        return false;
    }
    logAction(QStringLiteral("восстановлен из архива игрок ID=%1").arg(playerId));
    autoPersist();
    refreshAll();
    statusBar()->showMessage(QStringLiteral("Игрок ID %1 восстановлен.").arg(playerId), 4000);
    return true;
}

void MainWindow::refreshAll()
{
    if (_club) {
        main_window_players::refreshPlayers(*this, *_club, _playersTab);
        main_window_tournaments::refreshTournaments(*this, *_club, _tournamentsTab, _finishedTournaments);
        statusBar()->showMessage(QStringLiteral("Клуб: %1 · участников: %2")
                                     .arg(QString::fromStdString(std::string(_club->getName())))
                                     .arg(_club->getPlayers().size()));
    }
    refreshMatches();
    refreshCalendar();
    if (_tabs) {
        main_window_extra_tabs::refreshExtraTabs(*this, _club.get(), *_tabs);
    }
}

void MainWindow::refreshMatches()
{
    if (_club) {
        main_window_matches::refreshMatches(*_club, _matchesTab, standaloneMatchControls());
    }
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

void MainWindow::logAction(const QString &action) const
{
    StorageManager::logAction(filePath(LOG_FILE).toStdString(), action.toStdString());
}

void MainWindow::message(const QString &text)
{
    QMessageBox::information(this, QStringLiteral("chessClub"), text);
}
