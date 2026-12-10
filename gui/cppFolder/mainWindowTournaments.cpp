#include "mainWindowTournaments.h"

#include <QAbstractItemView>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLayoutItem>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QMetaObject>
#include <QPushButton>
#include <QScrollArea>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTime>
#include <QVariant>
#include <QVBoxLayout>
#include <QVector>
#include <QWidget>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <memory>
#include <ranges>
#include <string>

#include "chestablemodel.h"
#include "chessClub.h"
#include "clubMatchService.h"
#include "clubTournamentService.h"
#include "dialogs.h"
#include "exceptions/exception.h"
#include "gamedialog.h"
#include "mainWindowUiHelpers.h"
#include "mainwindow.h"
#include "match.h"
#include "matchResult.h"
#include "player.h"
#include "schedulevalidator.h"
#include "tournament.h"
#include "tournamentDraw.h"
#include "tournamentSystem.h"

namespace {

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

namespace main_window_tournaments {

QStringList tournamentHeaders()
{
    return {
        QStringLiteral("ID"), QStringLiteral("Название"), QStringLiteral("Контроль"),
        QStringLiteral("Система"), QStringLiteral("Участники"), QStringLiteral("Нужно игроков"),
        QStringLiteral("Партии"), QStringLiteral("Статус")
    };
}

QString tournamentStatusLabel(const chessClub *club, const QSet<int> &finishedTournaments, int tournamentId)
{
    if (const auto t = club ? club->findEventById(tournamentId) : nullptr;
        t && isTournamentCompleted(t)) {
        return QStringLiteral("Завершён");
    }
    return finishedTournaments.contains(tournamentId)
        ? QStringLiteral("Сформирован")
        : QStringLiteral("Набор состава");
}

void refreshTournaments(MainWindow &window,
                        chessClub &club,
                        MainWindowTab &tournamentsTab,
                        const QSet<int> &finishedTournaments)
{
    Q_UNUSED(window);
    QVector<ChessTableModel::Row> rows;

    for (const auto &tournament : club.getEvents()) {
        if (!tournament || tournament->isArchived()) {
            continue;
        }

        const int tid = tournament->getId();
        const QString titleStr = toQString(tournament->getTitle());
        const QString ctrlStr = timeControlName(tournament->getTimeControl());
        const QString sysStr = systemNameDisplay(tournament);
        const int enrolledCount = static_cast<int>(tournament->getParticipants().size());
        const int matchCount = static_cast<int>(tournament->getMatches().size());
        const QString statusStr = tournamentStatusLabel(&club, finishedTournaments, tid);

        ChessTableModel::Row row;
        row.id = tid;
        row.muted = finishedTournaments.contains(tid) || isTournamentCompleted(tournament);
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

    tournamentsTab.model->resetRows(tournamentHeaders(), rows);
    configureFixedTable(tournamentsTab.view, {65, 260, 115, 200, 105, 115, 85, 135});
}

void addTournament(MainWindow &window, chessClub &club)
{
    AddTournamentDialog dialog(&window);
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
        const int id = club.nextEventId();
        club.addEvent(std::make_shared<Tournament>(
            id, dialog.title().toStdString(),
            static_cast<Tournament::TimeControl>(dialog.timeControl()),
            system, dialog.maxPlayers()));

        window.logAction(QStringLiteral("добавлен турнир ID=%1, нужно игроков=%2").arg(id).arg(dialog.maxPlayers()));
        window.autoPersist();
        window.refreshAll();
        window.statusBar()->showMessage(
            QStringLiteral("Турнир добавлен, ID %1 (обязательно игроков: %2)").arg(id).arg(dialog.maxPlayers()), 4000);
    } catch (const ChessException &e) {
        QMessageBox::warning(&window, QStringLiteral("Ошибка"), e.what());
    }
}

void finishTournament(MainWindow &window, chessClub &club, QSet<int> &finishedTournaments, int tournamentId)
{
    if (tournamentId < 0) {
        QMessageBox::information(&window, QStringLiteral("chessClub"), QStringLiteral("Выберите турнир в таблице."));
        return;
    }

    auto tournament = club.findEventById(tournamentId);
    if (!tournament) {
        QMessageBox::information(&window, QStringLiteral("chessClub"), QStringLiteral("Турнир не найден."));
        return;
    }

    if (finishedTournaments.contains(tournamentId)) {
        QMessageBox::information(&window, QStringLiteral("chessClub"),
                                 QStringLiteral("Состав турнира уже сформирован и зафиксирован."));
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
        QMessageBox::warning(&window, QStringLiteral("Неполный состав"),
                             QStringLiteral("Для формирования турнира нужно ровно %1 игроков (сейчас записано %2).")
                                 .arg(requiredCount)
                                 .arg(enrolledCount));
        return;
    }

    if (!askRuConfirm(
            &window,
            QStringLiteral("Сформировать турнир"),
            QStringLiteral("Сформировать турнир «%1» (ID %2) с составом участников (%3/%3)?\n"
                           "После формирования изменять состав участников нельзя.")
                .arg(toQString(tournament->getTitle()))
                .arg(tournamentId)
                .arg(requiredCount))) {
        return;
    }

    finishedTournaments.insert(tournamentId);
    window.logAction(QStringLiteral("сформирован состав турнира ID=%1").arg(tournamentId));
    window.autoPersist();
    window.refreshAll();
    window.statusBar()->showMessage(QStringLiteral("Турнир ID %1 сформирован.").arg(tournamentId), 4000);
}

void deleteTournament(MainWindow &window, chessClub &club, QSet<int> &finishedTournaments, int id)
{
    if (id < 0) {
        QMessageBox::information(&window, QStringLiteral("chessClub"), QStringLiteral("Выберите турнир в таблице."));
        return;
    }

    auto tournament = club.findEventById(id);
    if (!tournament) {
        QMessageBox::information(&window, QStringLiteral("chessClub"), QStringLiteral("Турнир не найден."));
        return;
    }

    if (isTournamentCompleted(tournament) || tournamentHasPlayedMatches(tournament)) {
        QMessageBox::warning(&window, QStringLiteral("Удаление невозможно"),
                             QStringLiteral("Нельзя удалить турнир, в котором уже есть сыгранные партии или который завершён."));
        return;
    }

    if (!askRuConfirm(&window, QStringLiteral("Удаление"),
                      QStringLiteral("Удалить турнир ID %1? Сыгранных партий в нём нет.").arg(id))) {
        return;
    }

    if (club.removeEvent(id)) {
        finishedTournaments.remove(id);
        eloAppliedTournaments().remove(id);
        window.logAction(QStringLiteral("удалён турнир ID=%1").arg(id));
        window.autoPersist();
        window.refreshAll();
        window.statusBar()->showMessage(QStringLiteral("Турнир удалён."), 4000);
    } else {
        QMessageBox::information(&window, QStringLiteral("chessClub"), QStringLiteral("Турнир не найден."));
    }
}

void enrollPlayer(MainWindow &window, chessClub &club, const QSet<int> &finishedTournaments, int tournamentId)
{
    if (tournamentId < 0) {
        QMessageBox::information(&window, QStringLiteral("chessClub"), QStringLiteral("Выберите турнир в таблице."));
        return;
    }

    if (finishedTournaments.contains(tournamentId)) {
        QMessageBox::information(&window, QStringLiteral("chessClub"),
                                 QStringLiteral("Состав турнира уже сформирован — изменять участников нельзя."));
        return;
    }

    auto tournament = club.findEventById(tournamentId);
    if (!tournament || tournament->isArchived()) {
        QMessageBox::information(&window, QStringLiteral("chessClub"),
                                 QStringLiteral("Турнир не найден или в архиве."));
        return;
    }

    QDialog dialog(&window);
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

    auto rebuildLists = [&window, &club, &finishedTournaments, tournamentId, tournament,
                         headerLabel, currentList, combo, enrollBtn, withdrawBtn]() {
        Q_UNUSED(window);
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
        for (const auto &player : club.getPlayers()) {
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

        const bool locked = finishedTournaments.contains(tournamentId);
        const bool hasSpace = static_cast<int>(tournament->getParticipants().size()) < tournament->getMaxPlayers();
        enrollBtn->setEnabled(!locked && combo->count() > 0 && hasSpace);
        withdrawBtn->setEnabled(!locked && currentList->currentItem() != nullptr);
    };

    rebuildLists();

    QObject::connect(enrollBtn, &QPushButton::clicked, &dialog,
                     [&window, &club, &dialog, &finishedTournaments, tournamentId, combo, rebuildLists]() {
        if (finishedTournaments.contains(tournamentId) || combo->count() == 0) {
            return;
        }
        const int playerId = combo->currentData().toInt();
        if (club.tournamentsService().enrollPlayer(tournamentId, playerId)) {
            window.logAction(QStringLiteral("запись игрока %1 на турнир %2").arg(playerId).arg(tournamentId));
            window.autoPersist();
            window.refreshAll();
            rebuildLists();
            window.statusBar()->showMessage(QStringLiteral("Игрок ID %1 записан.").arg(playerId), 4000);
        } else {
            QMessageBox::warning(&dialog, QStringLiteral("Запись на турнир"),
                                 QStringLiteral("Не удалось: достигнуто обязательное число участников или игрок уже записан."));
        }
    });

    QObject::connect(withdrawBtn, &QPushButton::clicked, &dialog,
                     [&window, &club, &finishedTournaments, tournamentId, currentList, rebuildLists]() {
        if (finishedTournaments.contains(tournamentId) || !currentList->currentItem()) {
            return;
        }
        const int playerId = currentList->currentItem()->data(Qt::UserRole).toInt();
        if (club.tournamentsService().withdrawPlayer(tournamentId, playerId)) {
            window.logAction(QStringLiteral("снятие игрока %1 с турнира %2").arg(playerId).arg(tournamentId));
            window.autoPersist();
            window.refreshAll();
            rebuildLists();
            window.statusBar()->showMessage(QStringLiteral("Игрок снят."), 4000);
        }
    });

    QObject::connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
}

void openTournamentMatch(MainWindow &window, chessClub &club, QWidget *parent, int tournamentId, int matchId)
{
    auto tournament = club.findEventById(tournamentId);
    auto match = club.findMatchById(matchId);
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
    GameDialog gameDlg(&club, matchId, tournament->getTimeControl(), parent, readOnly);
    gameDlg.exec();

    if (!readOnly && isTournamentCompleted(tournament) && !eloAppliedTournaments().contains(tournamentId)) {
        applyTournamentEloIfCompleted(tournament);
        window.logAction(QStringLiteral("начислен/списан ELO за завершение турнира ID=%1").arg(tournamentId));
    }

    window.autoPersist();
    window.refreshAll();
}

void showTournamentInfo(MainWindow &window, chessClub &club, QSet<int> &finishedTournaments, int tournamentId)
{
    if (tournamentId < 0) {
        QMessageBox::information(&window, QStringLiteral("chessClub"), QStringLiteral("Выберите турнир в таблице."));
        return;
    }

    auto tournament = club.findEventById(tournamentId);
    if (!tournament) {
        QMessageBox::information(&window, QStringLiteral("chessClub"), QStringLiteral("Турнир не найден."));
        return;
    }

    QDialog dialog(&window);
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

    auto reloadTournamentView = [&window, &dialog, &finishedTournaments, tournamentId, tournament, summaryLabel,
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
        const bool formed = finishedTournaments.contains(tournamentId);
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

                    QObject::connect(cardBtn, &QPushButton::clicked, &dialog, [&window, &dialog, tournamentId, mid]() {
                        window.openTournamentMatch(&dialog, tournamentId, mid);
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

    QObject::connect(drawBtn, &QPushButton::clicked, &dialog,
                     [&window, &club, &dialog, &finishedTournaments, tournamentId, tournament, reloadTournamentView]() {
        if (!finishedTournaments.contains(tournamentId)) {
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
            if (!club.findPlayerById(wId) || !club.findPlayerById(bId)) {
                continue;
            }

            DateTime dt(1, 1, 2026, 15, 0, 0);
            if (!findNextFreeTournamentSlot(club, wId, bId, tournament->getTimeControl(), dt)) {
                continue;
            }

            const int newMatchId = club.nextMatchId();
            if (club.matchesService().createMatchInTournament(newMatchId, tournamentId, wId, bId, dt)) {
                if (auto created = club.findMatchById(newMatchId)) {
                    created->setTournamentId(tournamentId);
                }
                ++createdCount;
            }
        }

        if (createdCount > 0) {
            window.logAction(QStringLiteral("автожеребьёвка тура турнира ID=%1: создано партий %2")
                                 .arg(tournamentId).arg(createdCount));
            window.autoPersist();
            window.refreshAll();
            reloadTournamentView();
            QMessageBox::information(&dialog, QStringLiteral("Жеребьёвка завершена"),
                                     QStringLiteral("Создано партий текущего тура: %1 (подобрано свободное время).")
                                         .arg(createdCount));
        } else {
            QMessageBox::warning(&dialog, QStringLiteral("Жеребьёвка"),
                                 QStringLiteral("Не удалось подобрать свободное время для партий текущего тура."));
        }
    });

    QObject::connect(matchesTable, &QTableWidget::doubleClicked, &dialog,
                     [&window, &club, &dialog, tournamentId, matchesTable, reloadTournamentView](const QModelIndex &index) {
        if (!index.isValid() || !matchesTable->item(index.row(), 0)) {
            return;
        }
        const int matchId = matchesTable->item(index.row(), 0)->data(Qt::UserRole).toInt();
        openTournamentMatch(window, club, &dialog, tournamentId, matchId);
        reloadTournamentView();
    });

    QObject::connect(managePlayersBtn, &QPushButton::clicked, &dialog,
                     [&window, &club, &finishedTournaments, tournamentId, reloadTournamentView]() {
        enrollPlayer(window, club, finishedTournaments, tournamentId);
        reloadTournamentView();
    });

    QObject::connect(formRosterBtn, &QPushButton::clicked, &dialog,
                     [&window, &dialog, &finishedTournaments, tournamentId, tournament, reloadTournamentView]() {
        if (finishedTournaments.contains(tournamentId)) {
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

        finishedTournaments.insert(tournamentId);
        window.logAction(QStringLiteral("сформирован состав турнира ID=%1").arg(tournamentId));
        window.autoPersist();
        window.refreshAll();
        reloadTournamentView();
        window.statusBar()->showMessage(QStringLiteral("Турнир ID %1 сформирован.").arg(tournamentId), 4000);
    });

    auto *closeRow = makeManaged<QHBoxLayout>();
    auto *closeBtn = makeOwned<QPushButton>(&dialog, QStringLiteral("Закрыть"));
    closeRow->addStretch();
    closeRow->addWidget(closeBtn);
    mainLayout->addLayout(closeRow);
    QObject::connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}

} // namespace main_window_tournaments