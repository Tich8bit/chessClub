#include "mainWindowTournaments.h"

#include <QAbstractItemView>
#include <QColor>
#include <QComboBox>
#include <QDateEdit>
#include <QDateTime>
#include <QDialog>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLayoutItem>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QSize>
#include <QSizePolicy>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTime>
#include <QVBoxLayout>
#include <QVariant>
#include <QVector>
#include <QWidget>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <memory>
#include <ranges>
#include <string>
#include "knockoutSystem.h"
#include "roundRobinSystem.h"
#include "swissSystem.h"
#include "chesTableModel.h"
#include "chessClub.h"
#include "clubMatchService.h"
#include "clubTournamentService.h"
#include "addPlayerDialog.h"
#include "addTournamentDialog.h"
#include "createMatchDialog.h"
#include "resultDialog.h"
#include "exceptions/exception.h"
#include "gameDialog.h"
#include "mainWindowUiHelpers.h"
#include "mainWindow.h"
#include "match.h"
#include "matchResult.h"
#include "player.h"
#include "scheduleValidator.h"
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
using tournament_draw::tournamentEloChanges;

struct TournamentInfoWidgets {
    QDialog *dialog = nullptr;
    QLabel *summaryLabel = nullptr;
    QTableWidget *standingsTable = nullptr;
    QTableWidget *matchesTable = nullptr;
    QWidget *bracketCanvas = nullptr;
    QHBoxLayout *bracketColumnsLayout = nullptr;
    QTableWidget *playersTable = nullptr;
    QTableWidget *detailsTable = nullptr;
    QPushButton *managePlayersBtn = nullptr;
    QPushButton *formRosterBtn = nullptr;
    QPushButton *drawBtn = nullptr;
    QPushButton *changeTimeBtn = nullptr;
    QPushButton *setManualResultBtn = nullptr;
};

struct EnrollDialogWidgets {
    QDialog *dialog = nullptr;
    QLabel *headerLabel = nullptr;
    QListWidget *currentList = nullptr;
    QComboBox *combo = nullptr;
    QPushButton *enrollBtn = nullptr;
    QPushButton *withdrawBtn = nullptr;
};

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

int ratingForTournamentControl(const std::shared_ptr<Player> &player, Tournament::TimeControl control)
{
    if (!player) {
        return 0;
    }
    const auto &ratings = player->getRatings();
    using enum Tournament::TimeControl;
    switch (control) {
    case Blitz:   return ratings.getBlitz();
    case Rapid:   return ratings.getRapid();
    case Classic: return ratings.getClassical();
    }
    return ratings.getClassical();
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
    if (const auto openIdx = detailed.indexOf('('); openIdx >= 0) {
        if (const auto closeIdx = detailed.lastIndexOf(')'); closeIdx > openIdx + 1) {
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

QString decoratedPlayerName(const std::shared_ptr<Player> &player)
{
    return playerNameOrDash(player);
}

bool tournamentHasPlayedMatches(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament) {
        return false;
    }
    return std::ranges::any_of(tournament->getMatches(), [](const auto &match) {
        return match && match->getResult().isPlayed();
    });
}

QString systemNameDisplay(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament || !tournament->getSystem()) {
        return {};
    }
    return QString::fromStdString(tournament->getSystem()->getName()).trimmed();
}

bool isKnockoutTournamentObj(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament || !tournament->getSystem()) {
        return false;
    }
    const QString sysLower = QString::fromStdString(tournament->getSystem()->getName()).toLower();
    return sysLower.contains(QStringLiteral("knockout"))
        || sysLower.contains(QStringLiteral("плей-офф"))
        || sysLower.contains(QStringLiteral("выбыван"));
}

bool tournamentHasThirdPlace(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament || !tournament->getSystem()) {
        return false;
    }
    const auto *ko = dynamic_cast<const KnockoutSystem *>(tournament->getSystem().get());
    return ko != nullptr && ko->hasThirdPlaceMatch();
}

int initialBracketStageMatches(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament) {
        return 0;
    }
    const int baseCount = std::max(static_cast<int>(tournament->getParticipants().size()),
                                  tournament->getMaxPlayers());
    if (baseCount < 2) {
        return 0;
    }
    int p = 2;
    while (p * 2 <= baseCount) {
        p *= 2;
    }
    return std::max(1, p / 2);
}

int countValidParticipants(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament) {
        return 0;
    }
    auto valid = tournament->getParticipants() | std::views::filter([](const auto &p) {
        return static_cast<bool>(p);
    });
    return static_cast<int>(std::ranges::distance(valid));
}

QDateTime alignToNextHalfHour(const QDateTime &dt)
{
    QDateTime cursor = dt;
    const auto minute = cursor.time().minute();
    if (minute == 0) {
        return cursor.addSecs(30 * 60);
    }
    if (minute <= 30) {
        cursor.setTime(QTime(cursor.time().hour(), 30, 0));
        return cursor;
    }
    cursor = cursor.addSecs(60 * 60);
    cursor.setTime(QTime(cursor.time().hour(), 0, 0));
    return cursor;
}

QDateTime initialDrawSearchCursor(const chessClub &club, const std::shared_ptr<Tournament> &tournament)
{
    QDateTime cursor = alignToNextHalfHour(QDateTime::currentDateTime());
    if (!tournament) {
        return cursor;
    }

    std::time_t latestEnd = 0;
    const int durationMin = ScheduleValidator::estimatedMatchDurationMin(tournament->getTimeControl());
    for (const auto &match : tournament->getMatches()) {
        if (!match) {
            continue;
        }
        std::time_t start = 0;
        QDate d;
        QTime t;
        if (ScheduleValidator::parseDateTimeString(match->getDate().toString(), start, d, t)) {
            const std::time_t end = start + static_cast<std::time_t>(durationMin) * 60;
            latestEnd = std::max(latestEnd, end);
        }
    }

    if (latestEnd > 0) {
        const QDateTime afterPrevRound = alignToNextHalfHour(QDateTime::fromSecsSinceEpoch(latestEnd));
        if (afterPrevRound > cursor) {
            cursor = afterPrevRound;
        }
    }

    (void)club;
    return cursor;
}

bool isSlotCandidateAvailable(const chessClub &club,
                              int whiteId,
                              int blackId,
                              int durationMin,
                              std::time_t nowEpoch,
                              const QDateTime &cursor,
                              const QVector<ScheduleSlot> &knownSlots)
{
    const QDate d = cursor.date();
    const QTime t = cursor.time();

    const auto startEpoch = ScheduleValidator::toLocalEpoch(
        d.year(), d.month(), d.day(), t.hour(), t.minute(), 0);
    if (startEpoch < nowEpoch) {
        return false;
    }

    ScheduleSlot candidate;
    candidate.kind = ScheduleEventKind::Match;
    candidate.start = startEpoch;
    candidate.end = startEpoch + static_cast<std::time_t>(durationMin) * 60;
    candidate.memberIds = {whiteId, blackId};
    candidate.label = QStringLiteral("Партия турнира");

    return !ScheduleValidator::findConflict(club, candidate, &knownSlots).hasConflict;
}

bool findNextFreeTournamentSlot(const chessClub &club,
                                int whiteId,
                                int blackId,
                                Tournament::TimeControl control,
                                DateTime &outDateTime,
                                QVector<ScheduleSlot> &knownSlots,
                                QDateTime &searchCursor)
{
    const auto durationMin = ScheduleValidator::estimatedMatchDurationMin(control);
    const auto nowEpoch = currentEpochSeconds();
    if (!searchCursor.isValid()) {
        searchCursor = alignToNextHalfHour(QDateTime::currentDateTime());
    }

    QDateTime probe = searchCursor;
    for (int step = 0; step < 60 * 48; ++step) {
        if (isSlotCandidateAvailable(club, whiteId, blackId, durationMin, nowEpoch, probe, knownSlots)) {
            const QDate d = probe.date();
            const QTime t = probe.time();
            const auto startEpoch = ScheduleValidator::toLocalEpoch(
                d.year(), d.month(), d.day(), t.hour(), t.minute(), 0);

            ScheduleSlot booked;
            booked.kind = ScheduleEventKind::Match;
            booked.start = startEpoch;
            booked.end = startEpoch + static_cast<std::time_t>(durationMin) * 60;
            booked.memberIds = {whiteId, blackId};
            booked.label = QStringLiteral("Партия турнира");
            knownSlots.push_back(booked);

            outDateTime = DateTime(d.day(), d.month(), d.year(), t.hour(), t.minute(), 0);
            searchCursor = probe.addSecs(static_cast<qint64>(durationMin) * 60);
            return true;
        }
        probe = probe.addSecs(30 * 60);
    }
    return false;
}

QString buildTournamentPhaseText(bool formed,
                                 bool completed,
                                 int playedCount,
                                 int totalMatches,
                                 int enrolledCount,
                                 int requiredCount)
{
    if (completed) {
        return QStringLiteral("Завершён (%1/%2 партий сыграно)").arg(playedCount).arg(totalMatches);
    }
    if (formed) {
        return QStringLiteral("Сформирован (%1/%2 партий сыграно)").arg(playedCount).arg(totalMatches);
    }
    return QStringLiteral("Набор состава (%1/%2 игроков)").arg(enrolledCount).arg(requiredCount);
}

QString knockoutStageNameBySlotSize(int slotMatchCount)
{
    if (slotMatchCount == 1) return QStringLiteral("Финал");
    if (slotMatchCount == 2) return QStringLiteral("1/2 финала");
    if (slotMatchCount == 4) return QStringLiteral("1/4 финала");
    if (slotMatchCount == 8) return QStringLiteral("1/8 финала");
    return {};
}

QString resolveStageTitle(const std::shared_ptr<Tournament> &tournament,
                          int stageIdx,
                          int stageMatchCount)
{
    if (isKnockoutTournamentObj(tournament)) {
        int slotCount = initialBracketStageMatches(tournament);
        const int maxBracketSteps = std::max(0, stageIdx);
        for (int i = 0; i < maxBracketSteps; ++i) {
            if (slotCount <= 1) {
                break;
            }
            slotCount = std::max(1, slotCount / 2);
        }
        if (slotCount > 0) {
            if (const QString named = knockoutStageNameBySlotSize(slotCount); !named.isEmpty()) {
                return named;
            }
        }
        if (const QString fallback = knockoutStageNameBySlotSize(stageMatchCount); !fallback.isEmpty()) {
            return fallback;
        }
        return QStringLiteral("Ступень %1").arg(stageIdx + 1);
    }

    if (tournament && tournament->getSystem()) {
        if (tournament->getSystem()->getTypeId() == 1) {
            return QStringLiteral("Тур %1").arg(stageIdx + 1);
        }
        const QString sysLower = QString::fromStdString(tournament->getSystem()->getName()).toLower();
        if (!sysLower.contains(QStringLiteral("swiss")) && !sysLower.contains(QStringLiteral("швейц"))) {
            return QStringLiteral("Круг %1").arg(stageIdx + 1);
        }
    }

    return QStringLiteral("Тур %1").arg(stageIdx + 1);
}

void clearLayoutWidgets(QLayout *layout)
{
    if (!layout) {
        return;
    }
    while (auto *rawItem = layout->takeAt(0)) {
        const std::unique_ptr<QLayoutItem> item(rawItem);
        if (auto *widget = item->widget()) {
            widget->hide();
            widget->setParent(nullptr);
            widget->deleteLater();
        }
    }
}

QTableWidgetItem *makeEloDeltaItem(bool completed, bool hasChangeRecord, int delta)
{
    if (!completed || !hasChangeRecord) {
        return makeCenteredTableItem(QStringLiteral("—"));
    }

    QString text;
    QColor fgColor;
    if (delta > 0) {
        text = QStringLiteral("▲ +%1").arg(delta);
        fgColor = QColor(QStringLiteral("#8fe3b0"));
    } else if (delta < 0) {
        text = QStringLiteral("▼ %1").arg(delta);
        fgColor = QColor(QStringLiteral("#f38ba8"));
    } else {
        text = QStringLiteral("• 0");
        fgColor = QColor(QStringLiteral("#b2aec4"));
    }

    auto *item = makeCenteredTableItem(text);
    item->setForeground(fgColor);
    QFont font = item->font();
    font.setBold(delta != 0);
    item->setFont(font);
    return item;
}

double standingDisplayScore(const Standing &entry, bool knockout)
{
    return knockout ? static_cast<double>(entry.wins) : entry.points;
}

bool areStandingsTied(const Standing &prev,
                       const Standing &curr,
                       const Collection<Match> &matches,
                       bool knockout)
{
    if (std::fabs(standingDisplayScore(prev, knockout) - standingDisplayScore(curr, knockout)) > 1e-9) {
        return false;
    }
    if (!prev.player || !curr.player) {
        return true;
    }

    double prevScore = 0.0;
    double currScore = 0.0;
    bool playedDirect = false;
    const int pId = prev.player->getId();
    const int cId = curr.player->getId();

    for (const auto &m : matches) {
        if (!m || !m->getResult().isPlayed() || !m->getWhitePlayer() || !m->getBlackPlayer()) {
            continue;
        }
        const int wId = m->getWhitePlayer()->getId();
        const int bId = m->getBlackPlayer()->getId();
        if (wId == pId && bId == cId) {
            prevScore += m->getResult().getWhiteScore();
            currScore += m->getResult().getBlackScore();
            playedDirect = true;
        } else if (wId == cId && bId == pId) {
            currScore += m->getResult().getWhiteScore();
            prevScore += m->getResult().getBlackScore();
            playedDirect = true;
        }
    }
    return !playedDirect || (std::fabs(prevScore - currScore) <= 1e-9);
}

void populateStandingsTable(QTableWidget *table, const std::shared_ptr<Tournament> &tournament)
{
    if (!table || !tournament) {
        return;
    }

    const auto standings = tournament->getStandings(true);
    const auto control = tournament->getTimeControl();
    const bool completed = isTournamentCompleted(tournament);
    const bool knockout = isKnockoutTournamentObj(tournament);
    const auto &eloMap = tournamentEloChanges(tournament->getId());
    const auto &matches = tournament->getMatches();
    table->setRowCount(static_cast<int>(standings.size()));

    int currentRank = 1;
    int distinctRankCount = 1;
    for (auto i = 0; i < static_cast<int>(standings.size()); ++i) {
        const auto &entry = standings[static_cast<size_t>(i)];
        if (i > 0) {
            const auto &prevEntry = standings[static_cast<size_t>(i - 1)];
            if (!areStandingsTied(prevEntry, entry, matches, knockout)) {
                ++distinctRankCount;
                currentRank = knockout ? distinctRankCount : (i + 1);
            }
        }

        const int pid = entry.player ? entry.player->getId() : -1;
        const auto currentRating = ratingForTournamentControl(entry.player, control);
        const bool hasRecord = completed && (pid > 0) && eloMap.contains(pid);
        const auto rec = hasRecord
            ? eloMap.value(pid)
            : tournament_draw::TournamentEloEntry{currentRating, currentRating, 0};

        const QString beforeAfterText = hasRecord
            ? QStringLiteral("%1 → %2").arg(rec.beforeRating).arg(rec.afterRating)
            : QStringLiteral("—");

        auto *posItem = makeCenteredTableItem(QStringLiteral("#%1").arg(currentRank));
        posItem->setData(Qt::UserRole, pid);

        auto *nameItem = makeTableItem(decoratedPlayerName(entry.player));
        styleArchivedItem(nameItem, isArchivedPlayer(entry.player));

        table->setItem(i, 0, posItem);
        table->setItem(i, 1, nameItem);
        table->setItem(i, 2, makeCenteredTableItem(QString::number(currentRating)));
        table->setItem(i, 3, makeCenteredTableItem(beforeAfterText));
        table->setItem(i, 4, makeEloDeltaItem(completed, hasRecord, rec.delta));
        table->setItem(i, 5, makeCenteredTableItem(QString::number(standingDisplayScore(entry, knockout))));
        table->setItem(i, 6, makeCenteredTableItem(
            QStringLiteral("%1 / %2 / %3").arg(entry.wins).arg(entry.draws).arg(entry.losses)));
    }
    configureFixedTable(table, {75, 260, 100, 130, 115, 85, 115});
}

void populateTournamentMatchesTable(QTableWidget *table,
                                    const std::shared_ptr<Tournament> &tournament,
                                    int totalMatches)
{
    if (!table || !tournament) {
        return;
    }
    table->setRowCount(totalMatches);
    int row = 0;
    for (const auto &m : tournament->getMatches()) {
        if (!m) {
            continue;
        }
        auto *idItem = makeCenteredTableItem(QString::number(m->getId()));
        idItem->setData(Qt::UserRole, m->getId());

        auto *whiteItem = makeTableItem(decoratedPlayerName(m->getWhitePlayer()));
        styleArchivedItem(whiteItem, isArchivedPlayer(m->getWhitePlayer()));

        auto *blackItem = makeTableItem(decoratedPlayerName(m->getBlackPlayer()));
        styleArchivedItem(blackItem, isArchivedPlayer(m->getBlackPlayer()));

        table->setItem(row, 0, idItem);
        table->setItem(row, 1, makeCenteredTableItem(QString::fromStdString(m->getDate().toString())));
        table->setItem(row, 2, whiteItem);
        table->setItem(row, 3, blackItem);
        table->setItem(row, 4, makeCenteredTableItem(matchStatusLabel(*m)));
        table->setItem(row, 5, makeCenteredTableItem(outcomeOnlyLabel(m->getResult())));
        table->setItem(row, 6, makeCenteredTableItem(extractReasonText(m->getResult())));
        ++row;
    }

    if (totalMatches > 0 && table->currentRow() < 0) {
        table->setCurrentCell(0, 0);
    }
    configureFixedTable(table, {55, 150, 175, 175, 110, 145, 145});
}

class MatchBracketCard : public QWidget
{
public:
    MatchBracketCard(MainWindow &window,
                     QDialog &dialog,
                     int tournamentId,
                     const std::shared_ptr<Match> &match,
                     const QString &stageName,
                     const QString &matchRoleLabel,
                     QWidget *parent)
        : QWidget(parent)
        , m_window(window)
        , m_dialog(dialog)
        , m_tournamentId(tournamentId)
        , m_match(match)
        , m_stageName(stageName)
        , m_roleLabel(matchRoleLabel)
    {
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        buildUi();
    }

private:
    static QString formatScore(double score)
    {
        if (std::fabs(score - 0.5) < 1e-6) {
            return QStringLiteral("0.5");
        }
        return QString::number(static_cast<int>(std::llround(score)));
    }

    QWidget *buildPlayerRow(QWidget *parent,
                            bool isWhite,
                            const QString &name,
                            const QString &scoreText,
                            bool isWinner,
                            bool archived)
    {
        auto *rowWidget = makeOwned<QWidget>(parent);
        rowWidget->setFixedSize(276, 32);
        rowWidget->setStyleSheet(isWinner
            ? QStringLiteral("background-color: #6b4e73;")
            : QStringLiteral("background-color: #2f313e;"));

        auto *layout = makeManaged<QHBoxLayout>(rowWidget);
        layout->setContentsMargins(0, 0, 10, 0);
        layout->setSpacing(8);

        auto *accent = makeOwned<QWidget>(rowWidget);
        accent->setFixedSize(4, 32);
        accent->setStyleSheet(isWinner
            ? QStringLiteral("background-color: #d498d4;")
            : QStringLiteral("background-color: transparent;"));

        auto *dot = makeOwned<QWidget>(rowWidget);
        dot->setFixedSize(10, 10);
        dot->setStyleSheet(isWhite
            ? QStringLiteral("background-color: #f4f2fb;")
            : QStringLiteral("background-color: #191b23;"));

        auto *nameLbl = makeOwned<QLabel>(rowWidget, name);
        nameLbl->setToolTip(name);
        const auto nonWinnerStyle = archived
            ? QStringLiteral("color: #9692a8; font-style: italic; font-size: 13px; background: transparent;")
            : QStringLiteral("color: #e4e1f0; font-weight: 500; font-size: 13px; background: transparent;");
        nameLbl->setStyleSheet(isWinner
            ? QStringLiteral("color: #ffffff; font-weight: 700; font-size: 13px; background: transparent;")
            : nonWinnerStyle);

        auto *scoreLbl = makeOwned<QLabel>(rowWidget, scoreText);
        scoreLbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        scoreLbl->setFixedWidth(28);
        scoreLbl->setStyleSheet(isWinner
            ? QStringLiteral("color: #ffffff; font-weight: 700; font-size: 13px; background: transparent;")
            : QStringLiteral("color: #b2aec4; font-weight: 600; font-size: 13px; background: transparent;"));

        layout->addWidget(accent);
        layout->addWidget(dot);
        layout->addWidget(nameLbl, 1);
        layout->addWidget(scoreLbl);

        return rowWidget;
    }

    void buildUi()
    {
        auto *outer = makeManaged<QVBoxLayout>(this);
        outer->setContentsMargins(0, 0, 0, 0);
        outer->setSpacing(0);

        const bool played = m_match && m_match->getResult().isPlayed();
        const bool past = m_match && isMatchInPast(*m_match);
        const bool canPlay = m_match && !played && !past;

        auto *card = makeOwned<QWidget>(this);
        card->setFixedWidth(300);
        card->setCursor(Qt::PointingHandCursor);
        card->setStyleSheet(canPlay
            ? QStringLiteral("background-color: #3a3c4c;")
            : QStringLiteral("background-color: #3d3f50;"));

        auto *cardLayout = makeManaged<QVBoxLayout>(card);
        cardLayout->setContentsMargins(12, 10, 12, 12);
        cardLayout->setSpacing(6);

        auto *headerRow = makeManaged<QHBoxLayout>();
        headerRow->setContentsMargins(0, 0, 0, 0);
        headerRow->setSpacing(6);

        const int mid = m_match ? m_match->getId() : 0;
        const QString idStr = m_roleLabel.isEmpty()
            ? QStringLiteral("#%1").arg(mid)
            : QStringLiteral("#%1 · %2").arg(mid).arg(m_roleLabel);

        auto *idLbl = makeOwned<QLabel>(card, idStr);
        idLbl->setStyleSheet(QStringLiteral("color: #b6b2c9; font-size: 11px; font-weight: 700; "
                                            "background: transparent;"));

        auto statusText = QStringLiteral("Не сыграна");
        auto statusColor = QStringLiteral("#e3b874");
        if (played && m_match) {
            statusText = extractReasonText(m_match->getResult());
            statusColor = QStringLiteral("#b4d8be");
        } else if (past) {
            statusText = QStringLiteral("Прошло");
            statusColor = QStringLiteral("#a29eb5");
        }

        auto *statusLbl = makeOwned<QLabel>(card, statusText);
        statusLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; font-weight: 600; "
                                                "background: transparent;").arg(statusColor));

        headerRow->addWidget(idLbl);
        headerRow->addStretch();
        headerRow->addWidget(statusLbl);
        cardLayout->addLayout(headerRow);

        const double wScore = (played && m_match) ? m_match->getResult().getWhiteScore() : 0.0;
        const double bScore = (played && m_match) ? m_match->getResult().getBlackScore() : 0.0;
        const bool whiteWon = played && (wScore > bScore);
        const bool blackWon = played && (bScore > wScore);

        const auto wPtr = m_match ? m_match->getWhitePlayer() : nullptr;
        const auto bPtr = m_match ? m_match->getBlackPlayer() : nullptr;

        cardLayout->addWidget(buildPlayerRow(
            card,
            true,
            decoratedPlayerName(wPtr),
            played ? formatScore(wScore) : QStringLiteral("—"),
            whiteWon,
            isArchivedPlayer(wPtr)));

        cardLayout->addWidget(buildPlayerRow(
            card,
            false,
            decoratedPlayerName(bPtr),
            played ? formatScore(bScore) : QStringLiteral("—"),
            blackWon,
            isArchivedPlayer(bPtr)));

        const QString dateStr = m_match ? QString::fromStdString(m_match->getDate().toString()) : QString();
        auto *footerRow = makeManaged<QHBoxLayout>();
        footerRow->setContentsMargins(2, 2, 2, 0);

        auto *dateLbl = makeOwned<QLabel>(card, dateStr);
        dateLbl->setStyleSheet(QStringLiteral("color: #9692a8; font-size: 11px; background: transparent;"));
        footerRow->addWidget(dateLbl);
        footerRow->addStretch();

        if (canPlay) {
            auto *playBtn = makeOwned<QPushButton>(card, QStringLiteral("Играть"));
            playBtn->setCursor(Qt::PointingHandCursor);
            playBtn->setFixedSize(96, 28);
            QObject::connect(playBtn, &QPushButton::clicked, &m_dialog, [this]() {
                triggerOpenMatch();
            });
            footerRow->addWidget(playBtn);
        }

        cardLayout->addLayout(footerRow);

        card->setToolTip(
            QStringLiteral("<b>Партия #%1</b> (%2%3)<br>"
                           "<b>Белые:</b> %4<br>"
                           "<b>Чёрные:</b> %5<br>"
                           "<b>Дата:</b> %6<br>"
                           "<b>Статус:</b> %7")
                .arg(mid)
                .arg(m_stageName)
                .arg(m_roleLabel.isEmpty() ? QString() : QStringLiteral(" — %1").arg(m_roleLabel))
                .arg(decoratedPlayerName(wPtr), decoratedPlayerName(bPtr), dateStr, statusText));

        outer->addWidget(card);
    }

    void triggerOpenMatch()
    {
        if (!m_match) {
            return;
        }
        const int mid = m_match->getId();
        m_window.openTournamentMatch(&m_dialog, m_tournamentId, mid);
        QMetaObject::invokeMethod(&m_dialog, [this]() { m_dialog.update(); }, Qt::QueuedConnection);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event && event->button() == Qt::LeftButton) {
            triggerOpenMatch();
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    MainWindow &m_window;
    QDialog &m_dialog;
    int m_tournamentId = -1;
    std::shared_ptr<Match> m_match;
    QString m_stageName;
    QString m_roleLabel;
};

void syncBracketCanvasSize(QWidget *canvas, QHBoxLayout *columnsLayout)
{
    if (!canvas || !columnsLayout) {
        return;
    }
    columnsLayout->activate();
    const QSize hint = columnsLayout->sizeHint();
    const int minW = std::max(hint.width(), 320);
    const int minH = std::max(hint.height(), 240);
    canvas->setMinimumSize(minW, minH);
    canvas->resize(minW, minH);
}

QString classifyKnockoutRole(const std::shared_ptr<Tournament> &tournament,
                             const QVector<std::shared_ptr<Match>> &stageMatches,
                             qsizetype mIdx,
                             bool hasThirdPlace,
                             bool isFinalSlotStage)
{
    if (!isKnockoutTournamentObj(tournament) || stageMatches.isEmpty()) {
        return {};
    }
    if (!hasThirdPlace || !isFinalSlotStage) {
        return {};
    }

    const auto &currentMatch = stageMatches[mIdx];
    const int wId = (currentMatch && currentMatch->getWhitePlayer()) ? currentMatch->getWhitePlayer()->getId() : -1;
    const int bId = (currentMatch && currentMatch->getBlackPlayer()) ? currentMatch->getBlackPlayer()->getId() : -1;

    // Collect distinct unordered player pairs in order of appearance on the final stage.
    QVector<QPair<int, int>> distinctPairs;
    for (const auto &m : stageMatches) {
        const int a = (m && m->getWhitePlayer()) ? m->getWhitePlayer()->getId() : -1;
        const int c = (m && m->getBlackPlayer()) ? m->getBlackPlayer()->getId() : -1;
        const QPair<int, int> key{std::min(a, c), std::max(a, c)};
        if (key.first > 0 && key.second > 0 && !distinctPairs.contains(key)) {
            distinctPairs.push_back(key);
        }
    }

    const QPair<int, int> thisKey{std::min(wId, bId), std::max(wId, bId)};
    const int pairIndex = distinctPairs.indexOf(thisKey);

    if (pairIndex == 0) {
        return QStringLiteral("Финал");
    }
    if (pairIndex == 1) {
        return QStringLiteral("За 3-е место");
    }

    // Fallback when there are only two matches and one has missing player data
    if (stageMatches.size() == 2) {
        return (mIdx == 0) ? QStringLiteral("Финал") : QStringLiteral("За 3-е место");
    }

    return {};
}

struct BracketStageArgs {
    int tournamentId = -1;
    int roundIndex = 0;
    bool isCurrentStage = false;
    int initialSlots = 0;
    bool hasThirdPlace = false;
};

QWidget *buildBracketStageColumn(MainWindow &window,
                                 QDialog &dialog,
                                 QWidget *canvas,
                                 const std::shared_ptr<Tournament> &tournament,
                                 const QVector<std::shared_ptr<Match>> &stageMatches,
                                 const BracketStageArgs &args)
{
    int slotsForRound = args.initialSlots;
    int remainingSteps = std::max(0, args.roundIndex);
    while (remainingSteps > 0 && slotsForRound > 1) {
        slotsForRound = std::max(1, slotsForRound / 2);
        --remainingSteps;
    }

    const bool isKnockout = isKnockoutTournamentObj(tournament);
    const bool isFinalSlotStage = isKnockout && args.hasThirdPlace && (slotsForRound == 1);
    const bool isFinalStageWithBronze = isFinalSlotStage && (stageMatches.size() >= 2);

    const QString stageName = isFinalStageWithBronze
        ? QStringLiteral("Финал и матч за 3-е место")
        : resolveStageTitle(tournament, args.roundIndex, static_cast<int>(stageMatches.size()));

    auto *colWidget = makeOwned<QWidget>(canvas);
    colWidget->setFixedWidth(316);
    colWidget->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    auto *colLayout = makeOwned<QVBoxLayout>(colWidget);
    colLayout->setSpacing(12);
    colLayout->setContentsMargins(4, 4, 4, 4);

    colLayout->addWidget(makeOwned<QLabel>(colWidget,
        QStringLiteral("<span style='font-size:15px; font-weight:700; color:#f2f1f7;'>%1%2</span>")
            .arg(stageName)
            .arg(args.isCurrentStage ? QStringLiteral(" · текущий") : QString())));

    for (qsizetype mIdx = 0; mIdx < stageMatches.size(); ++mIdx) {
        const QString roleLabel = classifyKnockoutRole(
            tournament, stageMatches, mIdx, args.hasThirdPlace, isFinalSlotStage);
        colLayout->addWidget(makeOwned<MatchBracketCard>(
            colWidget, window, dialog, args.tournamentId, stageMatches[mIdx], stageName, roleLabel));
    }

    colLayout->addStretch();
    return colWidget;
}

void populateBracketView(MainWindow &window,
                         QDialog &dialog,
                         QWidget *canvas,
                         QHBoxLayout *columnsLayout,
                         const std::shared_ptr<Tournament> &tournament,
                         int tournamentId)
{
    clearLayoutWidgets(columnsLayout);
    if (!tournament) {
        syncBracketCanvasSize(canvas, columnsLayout);
        return;
    }

    QVector<std::shared_ptr<Match>> validMatches;
    for (const auto &m : tournament->getMatches()) {
        if (m) {
            validMatches.push_back(m);
        }
    }

    if (validMatches.isEmpty()) {
        columnsLayout->addWidget(makeOwned<QLabel>(canvas,
            QStringLiteral("Партии текущего тура ещё не созданы. Сформируйте полный состав и нажмите «Жеребьёвка».")));
        syncBracketCanvasSize(canvas, columnsLayout);
        return;
    }

    const auto stages = splitTournamentStages(tournament, validMatches);
    const auto totalStages = static_cast<int>(stages.size());
    const bool completed = isTournamentCompleted(tournament);
    const bool hasThirdPlace = isKnockoutTournamentObj(tournament) && tournamentHasThirdPlace(tournament);
    const int initialSlots = initialBracketStageMatches(tournament);

    for (auto rIdx = 0; rIdx < totalStages; ++rIdx) {
        const bool isCurrentStage = !completed && (rIdx == totalStages - 1);
        const BracketStageArgs stageArgs{
            tournamentId, rIdx, isCurrentStage, initialSlots, hasThirdPlace
        };
        columnsLayout->addWidget(buildBracketStageColumn(
            window, dialog, canvas, tournament, stages[rIdx], stageArgs));
    }
    columnsLayout->addStretch();
    syncBracketCanvasSize(canvas, columnsLayout);
}

void populateTournamentPlayersTable(QTableWidget *table,
                                    const std::shared_ptr<Tournament> &tournament,
                                    int enrolledCount)
{
    table->setRowCount(enrolledCount);
    int row = 0;
    for (const auto &player : tournament->getParticipants()) {
        if (!player) {
            continue;
        }
        const bool archived = isArchivedPlayer(player);

        auto *idItem = makeCenteredTableItem(QString::number(player->getId()));
        idItem->setData(Qt::UserRole, player->getId());

        auto *nameItem = makeTableItem(decoratedPlayerName(player));
        styleArchivedItem(nameItem, archived);

        table->setItem(row, 0, idItem);
        table->setItem(row, 1, nameItem);
        ++row;
    }
    configureFixedTable(table, {85, 420});
}

struct TournamentDetailsMeta {
    bool formed = false;
    bool completed = false;
    int playedCount = 0;
    int totalMatches = 0;
    int enrolledCount = 0;
    int requiredCount = 0;
};

void appendSystemDetailsRows(QVector<QPair<QString, QString>> &rows,
                             const std::shared_ptr<Tournament> &tournament,
                             int requiredCount)
{
    const auto sys = tournament ? tournament->getSystem() : nullptr;
    if (!sys) {
        return;
    }

    if (const auto *ko = dynamic_cast<const KnockoutSystem *>(sys.get())) {
        rows.push_back({QStringLiteral("Матч за 3-е место"),
                        ko->hasThirdPlaceMatch() ? QStringLiteral("Присутствует") : QStringLiteral("Отсутствует")});
        int bracketSlots = initialBracketStageMatches(tournament);
        int stagesCount = 0;
        while (bracketSlots >= 1) {
            ++stagesCount;
            bracketSlots = (bracketSlots == 1) ? 0 : (bracketSlots / 2);
        }
        if (stagesCount > 0) {
            rows.push_back({QStringLiteral("Стадий плей-офф"), QString::number(stagesCount)});
        }
        rows.push_back({QStringLiteral("Подсчёт очков в таблице"),
                        QStringLiteral("По победам в основной сетке (ничьи переигрываются)")});
        return;
    }

    if (const auto *rr = dynamic_cast<const RoundRobinSystem *>(sys.get())) {
        rows.push_back({QStringLiteral("Количество кругов"), QString::number(rr->circlesCount())});
        rows.push_back({QStringLiteral("Чередование цветов по кругам"),
                        rr->alternateColors() ? QStringLiteral("Включено") : QStringLiteral("Выключено")});
        const int matchesPerCircle = (requiredCount * std::max(0, requiredCount - 1)) / 2;
        rows.push_back({QStringLiteral("Партий в одном круге"), QString::number(matchesPerCircle)});
        return;
    }

    if (const auto *sw = dynamic_cast<const SwissSystem *>(sys.get())) {
        rows.push_back({QStringLiteral("Количество туров"), QString::number(sw->roundsCount())});
        rows.push_back({QStringLiteral("Повторные встречи"),
                        sw->avoidRematches() ? QStringLiteral("Запрещены") : QStringLiteral("Разрешены")});
    }
}

QVector<QPair<QString, QString>> buildTournamentDetailsRows(
    const std::shared_ptr<Tournament> &tournament,
    const TournamentDetailsMeta &meta)
{
    QVector<QPair<QString, QString>> rows;
    if (!tournament) {
        return rows;
    }

    const QString statusStr = buildTournamentPhaseText(
        meta.formed, meta.completed, meta.playedCount,
        meta.totalMatches, meta.enrolledCount, meta.requiredCount);

    rows.push_back({QStringLiteral("ID турнира"), QString::number(tournament->getId())});
    rows.push_back({QStringLiteral("Название турнира"), toQString(tournament->getTitle())});
    rows.push_back({QStringLiteral("Статус"), statusStr});
    rows.push_back({QStringLiteral("Контроль времени"), timeControlName(tournament->getTimeControl())});
    rows.push_back({QStringLiteral("Система проведения"), systemNameDisplay(tournament)});
    rows.push_back({QStringLiteral("Участники"),
                    QStringLiteral("%1 из %2 обязательных").arg(meta.enrolledCount).arg(meta.requiredCount)});
    rows.push_back({QStringLiteral("Партии"),
                    QStringLiteral("Сыграно %1 из %2").arg(meta.playedCount).arg(meta.totalMatches)});

    appendSystemDetailsRows(rows, tournament, meta.requiredCount);

    const bool eloApplied = eloAppliedTournaments().contains(tournament->getId());
    rows.push_back({QStringLiteral("Пересчёт рейтинга ELO"),
                    eloApplied ? QStringLiteral("Выполнен после завершения")
                               : QStringLiteral("Ожидает завершения турнира")});
    return rows;
}

void populateTournamentDetailsTable(QTableWidget *table,
                                    const std::shared_ptr<Tournament> &tournament,
                                    const TournamentDetailsMeta &meta)
{
    if (!table) {
        return;
    }
    const auto rows = buildTournamentDetailsRows(tournament, meta);
    table->setRowCount(static_cast<int>(rows.size()));
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        auto *paramItem = makeTableItem(rows[i].first);
        QFont f = paramItem->font();
        f.setBold(true);
        paramItem->setFont(f);

        auto *valItem = makeTableItem(rows[i].second);
        table->setItem(i, 0, paramItem);
        table->setItem(i, 1, valItem);
    }
    configureFixedTable(table, {300, 620});
}

void refreshTournamentInfoDialog(MainWindow &window,
                                 TournamentInfoWidgets &ui,
                                 const QSet<int> &finishedTournaments,
                                 int tournamentId,
                                 const std::shared_ptr<Tournament> &tournament)
{
    int totalMatches = 0;
    int playedCount = 0;
    int unplayedCount = 0;
    for (const auto &m : tournament->getMatches()) {
        if (!m) {
            continue;
        }
        ++totalMatches;
        if (m->getResult().isPlayed()) {
            ++playedCount;
        } else {
            ++unplayedCount;
        }
    }

    const auto enrolledCount = countValidParticipants(tournament);
    const auto requiredCount = tournament->getMaxPlayers();
    const bool rosterComplete = (enrolledCount == requiredCount) && (requiredCount >= 2);
    const bool formed = finishedTournaments.contains(tournamentId);
    const bool completed = isTournamentCompleted(tournament);

    ui.managePlayersBtn->setEnabled(!formed);
    ui.formRosterBtn->setEnabled(!formed && rosterComplete);
    ui.drawBtn->setEnabled(formed && !completed && enrolledCount >= 2 && unplayedCount == 0);
    const int selRow = ui.matchesTable ? ui.matchesTable->currentRow() : -1;
    const int mid = (selRow >= 0 && ui.matchesTable->item(selRow, 0))
        ? ui.matchesTable->item(selRow, 0)->data(Qt::UserRole).toInt()
        : -1;
    const bool canEditUnplayed = (mid > 0) && std::ranges::any_of(
        tournament->getMatches(), [mid](const auto &m) {
            return m && m->getId() == mid && !m->getResult().isPlayed();
        });
    if (ui.changeTimeBtn) {
        ui.changeTimeBtn->setEnabled(canEditUnplayed);
    }
    if (ui.setManualResultBtn) {
        ui.setManualResultBtn->setEnabled(canEditUnplayed);
    }

    const QString phaseText = buildTournamentPhaseText(
        formed, completed, playedCount, totalMatches, enrolledCount, requiredCount);

    ui.summaryLabel->setText(
        QStringLiteral("<b>%1</b> · Статус: <b>%2</b>")
            .arg(toQString(tournament->getTitle()))
            .arg(phaseText));

    populateStandingsTable(ui.standingsTable, tournament);
    populateTournamentMatchesTable(ui.matchesTable, tournament, totalMatches);
    populateBracketView(window, *ui.dialog, ui.bracketCanvas, ui.bracketColumnsLayout, tournament, tournamentId);
    populateTournamentPlayersTable(ui.playersTable, tournament, enrolledCount);
    const TournamentDetailsMeta detailsMeta{
        formed, completed, playedCount, totalMatches, enrolledCount, requiredCount
    };
    populateTournamentDetailsTable(ui.detailsTable, tournament, detailsMeta);
}

bool createPairMatchForTournament(chessClub &club,
                                  int tournamentId,
                                  int wId,
                                  int bId,
                                  const DateTime &dt,
                                  bool knockout)
{
    auto pWhite = club.findPlayerById(wId);
    auto pBlack = club.findPlayerById(bId);
    if (!pWhite || !pBlack) {
        return false;
    }

    const int newMatchId = club.nextMatchId();
    const bool hasArchivedPlayer = pWhite->isArchived() || pBlack->isArchived();
    if (const bool createdOk = (knockout || hasArchivedPlayer)
            ? club.matchesService().createKnockoutMatchWithForfeitIfArchived(newMatchId, tournamentId, wId, bId, dt)
            : club.matchesService().createMatchInTournament(newMatchId, tournamentId, wId, bId, dt);
        !createdOk) {
        return false;
    }

    if (auto created = club.findMatchById(newMatchId)) {
        created->setTournamentId(tournamentId);
    }
    return true;
}

bool isTimeSlotAvailableForMatchReschedule(const chessClub &club,
                                          const std::shared_ptr<Match> &match,
                                          Tournament::TimeControl control,
                                          const QDate &date,
                                          const QTime &time,
                                          QString &outError)
{
    if (!match) {
        outError = QStringLiteral("Партия не найдена.");
        return false;
    }

    if (!date.isValid() || !time.isValid()) {
        outError = QStringLiteral("Некорректные дата или время.");
        return false;
    }

    const int durationMin = ScheduleValidator::estimatedMatchDurationMin(control);
    if (const QDateTime chosenDt(date, time); chosenDt < QDateTime::currentDateTime().addSecs(-60)) {
        outError = QStringLiteral("Нельзя перенести партию на прошедшее время.");
        return false;
    }

    const auto startEpoch = ScheduleValidator::toLocalEpoch(
        date.year(), date.month(), date.day(), time.hour(), time.minute(), 0);
    const auto endEpoch = startEpoch + static_cast<std::time_t>(durationMin) * 60;

    const int whiteId = match->getWhitePlayer() ? match->getWhitePlayer()->getId() : -1;
    const int blackId = match->getBlackPlayer() ? match->getBlackPlayer()->getId() : -1;

    std::time_t oldStart = 0;
    QDate oldD;
    QTime oldT;
    const bool hasOld = ScheduleValidator::parseDateTimeString(
        match->getDate().toString(), oldStart, oldD, oldT);
    const std::time_t oldEnd = hasOld ? (oldStart + static_cast<std::time_t>(durationMin) * 60) : 0;

    const auto allSlots = ScheduleValidator::collectActiveSlots(club);
    for (const auto &slot : allSlots) {
        if (const bool isSelfMatchSlot = hasOld
            && slot.kind == ScheduleEventKind::Match
            && slot.start == oldStart
            && slot.end == oldEnd;
            isSelfMatchSlot) {
            continue;
        }

        if (const bool overlapsTime = (startEpoch < slot.end) && (endEpoch > slot.start);
            !overlapsTime) {
            continue;
        }

        const bool whiteBusy = (whiteId > 0) && slot.memberIds.contains(whiteId);
        const bool blackBusy = (blackId > 0) && slot.memberIds.contains(blackId);
        if (whiteBusy || blackBusy) {
            if (whiteBusy && blackBusy) {
                outError = QStringLiteral("Оба игрока уже заняты в выбранный интервал времени.");
            } else if (whiteBusy) {
                outError = QStringLiteral("Игрок белых уже занят в выбранный интервал времени.");
            } else {
                outError = QStringLiteral("Игрок чёрных уже занят в выбранный интервал времени.");
            }
            return false;
        }
    }

    return true;
}

void changeMatchTimeAction(MainWindow &window,
                           const chessClub &club,
                           QDialog *dialog,
                           int tournamentId,
                           const std::shared_ptr<Tournament> &tournament,
                           int matchId)
{
    if (!tournament || matchId <= 0) {
        QMessageBox::information(dialog, QStringLiteral("Партия"),
                                 QStringLiteral("Выберите партию в таблице."));
        return;
    }

    auto match = club.findMatchById(matchId);
    if (!match) {
        QMessageBox::information(dialog, QStringLiteral("Партия"),
                                 QStringLiteral("Партия не найдена."));
        return;
    }

    if (match->getResult().isPlayed()) {
        QMessageBox::information(dialog, QStringLiteral("Время партии"),
                                 QStringLiteral("Нельзя изменить время уже сыгранной партии."));
        return;
    }

    QDate initialDate = QDate::currentDate();
    QTime initialTime = alignToNextHalfHour(QDateTime::currentDateTime()).time();
    std::time_t parsedEpoch = 0;
    QDate parsedD;
    if (QTime parsedT;
        ScheduleValidator::parseDateTimeString(match->getDate().toString(), parsedEpoch, parsedD, parsedT)
        && parsedD.isValid() && parsedT.isValid()) {
        initialDate = parsedD;
        initialTime = parsedT;
    }

    QDialog timeDlg(dialog);
    timeDlg.setWindowTitle(QStringLiteral("Изменить время · Партия #%1").arg(matchId));
    timeDlg.resize(440, 210);

    auto *layout = makeOwned<QVBoxLayout>(&timeDlg);
    auto *form = makeManaged<QFormLayout>();

    auto *dateEdit = makeOwned<QDateEdit>(&timeDlg, initialDate);
    dateEdit->setMinimumDate(QDate::currentDate());
    dateEdit->setDisplayFormat(QStringLiteral("dd.MM.yyyy"));

    auto *timeEdit = makeOwned<QTimeEdit>(&timeDlg, initialTime);
    timeEdit->setDisplayFormat(QStringLiteral("HH:mm"));

    form->addRow(QStringLiteral("Дата:"), dateEdit);
    form->addRow(QStringLiteral("Время:"), timeEdit);
    layout->addLayout(form);

    auto *availabilityLabel = makeOwned<QLabel>(&timeDlg);
    availabilityLabel->setWordWrap(true);
    layout->addWidget(availabilityLabel);

    auto *hintLabel = makeOwned<QLabel>(
        &timeDlg,
        QStringLiteral("Доступное время: 00:00–23:59. Параллельные партии других игроков разрешены; проверяется занятость белых и чёрных."));
    hintLabel->setStyleSheet(QStringLiteral("color: #b7b2c9; font-size: 12px;"));
    layout->addWidget(hintLabel);

    auto *btnRow = makeManaged<QHBoxLayout>();
    btnRow->addStretch();
    auto *okBtn = makeOwned<QPushButton>(&timeDlg, QStringLiteral("Сохранить"));
    auto *cancelBtn = makeOwned<QPushButton>(&timeDlg, QStringLiteral("Отмена"));
    okBtn->setDefault(true);
    btnRow->addWidget(okBtn);
    btnRow->addWidget(cancelBtn);
    layout->addLayout(btnRow);

    auto refreshAvailability = [&club, match, tournament, dateEdit, timeEdit, availabilityLabel]() {
        QString err;
        const bool ok = isTimeSlotAvailableForMatchReschedule(
            club, match, tournament->getTimeControl(), dateEdit->date(), timeEdit->time(), err);
        if (ok) {
            availabilityLabel->setText(
                QStringLiteral("Оба игрока и слот в клубе свободны на выбранное время."));
            availabilityLabel->setStyleSheet(QStringLiteral("color: #8fe3b0; font-size: 12px; font-weight: 600;"));
        } else {
            availabilityLabel->setText(err);
            availabilityLabel->setStyleSheet(QStringLiteral("color: #f38ba8; font-size: 12px; font-weight: 600;"));
        }
    };
    refreshAvailability();

    QObject::connect(dateEdit, &QDateEdit::dateChanged, &timeDlg, [refreshAvailability](const QDate &) {
        refreshAvailability();
    });
    QObject::connect(timeEdit, &QTimeEdit::timeChanged, &timeDlg, [refreshAvailability](const QTime &) {
        refreshAvailability();
    });
    QObject::connect(cancelBtn, &QPushButton::clicked, &timeDlg, &QDialog::reject);
    QObject::connect(okBtn, &QPushButton::clicked, &timeDlg, [&timeDlg, &club, match, tournament, dateEdit, timeEdit]() {
        if (QString err; !isTimeSlotAvailableForMatchReschedule(
                club, match, tournament->getTimeControl(), dateEdit->date(), timeEdit->time(), err)) {
            QMessageBox::warning(&timeDlg, QStringLiteral("Проверка времени"), err);
            return;
        }
        timeDlg.accept();
    });

    prepareSpinAndEditWidgets(&timeDlg);
    if (timeDlg.exec() != QDialog::Accepted) {
        return;
    }

    const QDate d = dateEdit->date();
    const QTime t = timeEdit->time();
    const_cast<DateTime &>(match->getDate()) = DateTime(d.day(), d.month(), d.year(), t.hour(), t.minute(), 0);

    window.logAction(QStringLiteral("изменено время партии ID=%1 в турнире ID=%2 на %3 %4")
                         .arg(matchId)
                         .arg(tournamentId)
                         .arg(d.toString(QStringLiteral("dd.MM.yyyy")))
                         .arg(t.toString(QStringLiteral("HH:mm"))));
    window.autoPersist();
    window.refreshAll();
    window.statusBar()->showMessage(
        QStringLiteral("Время партии #%1 обновлено.").arg(matchId), 4000);
}

void runDrawAction(MainWindow &window,
                   chessClub &club,
                   QDialog *dialog,
                   const QSet<int> &finishedTournaments,
                   int tournamentId,
                   const std::shared_ptr<Tournament> &tournament)
{
    if (!finishedTournaments.contains(tournamentId)) {
        QMessageBox::information(dialog, QStringLiteral("Состав не сформирован"),
                                 QStringLiteral("Сначала наберите обязательное число участников и нажмите «Сформировать»."));
        return;
    }

    if (isTournamentCompleted(tournament)) {
        QMessageBox::information(dialog, QStringLiteral("Турнир завершён"),
                                 QStringLiteral("Все партии турнира уже сыграны, жеребьёвка больше не требуется."));
        return;
    }

    if (const bool hasUnplayed = std::ranges::any_of(tournament->getMatches(), [](const auto &m) {
        return m && !m->getResult().isPlayed();
    }); hasUnplayed) {
        QMessageBox::information(dialog, QStringLiteral("Текущий тур не завершён"),
                                 QStringLiteral("Сначала завершите все несыгранные партии текущего тура."));
        return;
    }

    const auto pairs = generateDrawPairs(tournament);
    if (pairs.isEmpty()) {
        QMessageBox::information(dialog, QStringLiteral("Жеребьёвка"),
                                 QStringLiteral("Новых пар для следующего тура нет."));
        return;
    }

    const bool knockout = isKnockoutTournamentObj(tournament);
    QVector<ScheduleSlot> knownSlots = ScheduleValidator::collectActiveSlots(club);
    QDateTime searchCursor = initialDrawSearchCursor(club, tournament);
    int createdCount = 0;

    for (const auto &[wId, bId] : pairs) {
        if (wId <= 0 || bId <= 0 || wId == bId) {
            continue;
        }

        DateTime dt(1, 1, 2026, 15, 0, 0);
        if (!findNextFreeTournamentSlot(club, wId, bId, tournament->getTimeControl(), dt, knownSlots, searchCursor)) {
            continue;
        }

        if (createPairMatchForTournament(club, tournamentId, wId, bId, dt, knockout)) {
            ++createdCount;
        }
    }

    if (createdCount > 0) {
        if (isTournamentCompleted(tournament) && !eloAppliedTournaments().contains(tournamentId)) {
            applyTournamentEloIfCompleted(tournament);
        }
        window.logAction(QStringLiteral("автожеребьёвка тура турнира ID=%1: создано партий %2")
                             .arg(tournamentId).arg(createdCount));
        window.autoPersist();
        window.refreshAll();
        QMessageBox::information(dialog, QStringLiteral("Жеребьёвка завершена"),
                                 QStringLiteral("Создано партий текущего тура: %1 (подобрано свободное время).")
                                     .arg(createdCount));
    } else {
        QMessageBox::warning(dialog, QStringLiteral("Жеребьёвка"),
                             QStringLiteral("Не удалось подобрать свободное время для партий текущего тура."));
    }
}

void confirmFormRoster(MainWindow &window,
                       QWidget *parent,
                       QSet<int> &finishedTournaments,
                       int tournamentId,
                       const std::shared_ptr<Tournament> &tournament)
{
    if (finishedTournaments.contains(tournamentId)) {
        return;
    }

    const auto enrolled = countValidParticipants(tournament);
    const auto required = tournament->getMaxPlayers();
    if (enrolled != required || required < 2) {
        QMessageBox::warning(parent, QStringLiteral("Неполный состав"),
                             QStringLiteral("Для формирования турнира нужно записать ровно %1 игроков (сейчас %2).")
                                 .arg(required).arg(enrolled));
        return;
    }

    if (!askRuConfirm(
            parent,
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
    window.statusBar()->showMessage(QStringLiteral("Турнир ID %1 сформирован.").arg(tournamentId), 4000);
}

void rebuildEnrollLists(const chessClub &club,
                        const QSet<int> &finishedTournaments,
                        int tournamentId,
                        const std::shared_ptr<Tournament> &tournament,
                        EnrollDialogWidgets &ui)
{
    const auto enrolledCount = countValidParticipants(tournament);
    ui.headerLabel->setText(QStringLiteral("Турнир: %1 (записано %2 из %3 обязательных)")
                                .arg(toQString(tournament->getTitle()))
                                .arg(enrolledCount)
                                .arg(tournament->getMaxPlayers()));

    ui.currentList->clear();
    for (const auto &player : tournament->getParticipants()) {
        if (!player) {
            continue;
        }
        const bool archived = isArchivedPlayer(player);
        auto *item = makeOwned<QListWidgetItem>(
            ui.currentList,
            QStringLiteral("ID %1 · %2").arg(player->getId()).arg(decoratedPlayerName(player)));
        item->setData(Qt::UserRole, player->getId());
        if (archived) {
            item->setForeground(QColor(QStringLiteral("#8e8a9c")));
        }
    }
    if (ui.currentList->count() > 0) {
        ui.currentList->setCurrentRow(0);
    }

    ui.combo->clear();
    const auto &participants = tournament->getParticipants();
    for (const auto &player : club.getPlayers()) {
        if (!player || player->isArchived()) {
            continue;
        }
        const bool already = std::ranges::any_of(participants, [&player](const auto &p) {
            return p && p->getId() == player->getId();
        });
        if (!already) {
            ui.combo->addItem(QStringLiteral("ID %1 · %2 (рейтинг %3)")
                                  .arg(player->getId())
                                  .arg(QString::fromStdString(player->getFullName()))
                                  .arg(ratingForTournamentControl(player, tournament->getTimeControl())),
                              player->getId());
        }
    }

    const bool locked = finishedTournaments.contains(tournamentId);
    const bool hasSpace = enrolledCount < tournament->getMaxPlayers();
    ui.enrollBtn->setEnabled(!locked && ui.combo->count() > 0 && hasSpace);
    ui.withdrawBtn->setEnabled(!locked && ui.currentList->currentItem() != nullptr);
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

void refreshTournaments(MainWindow &,
                        const chessClub &club,
                        MainWindowTab &tournamentsTab,
                        const QSet<int> &finishedTournaments)
{
    QVector<ChessTableModel::Row> rows;

    for (const auto &tournament : club.getEvents()) {
        if (!tournament || tournament->isArchived()) {
            continue;
        }

        const auto tid = tournament->getId();
        const bool completed = isTournamentCompleted(tournament);
        const bool formed = finishedTournaments.contains(tid);
        const QString titleStr = toQString(tournament->getTitle());
        const QString ctrlStr = timeControlName(tournament->getTimeControl());
        const QString sysStr = systemNameDisplay(tournament);
        const auto enrolledCount = static_cast<int>(tournament->getParticipants().size());
        const auto matchCount = static_cast<int>(tournament->getMatches().size());
        const QString statusStr = tournamentStatusLabel(&club, finishedTournaments, tid);

        ChessTableModel::Row row;
        row.id = tid;
        row.muted = false;
        row.foregrounds = QVector<QColor>(8, QColor());
        row.backgrounds = QVector<QColor>(8, QColor());
        if (completed) {
            row.foregrounds[7] = QColor(QStringLiteral("#e8a2ad"));
            row.backgrounds[7] = QColor(QStringLiteral("#543642"));
        } else if (formed) {
            row.foregrounds[7] = QColor(QStringLiteral("#8fe3b0"));
            row.backgrounds[7] = QColor(QStringLiteral("#2c4a39"));
        } else {
            row.foregrounds[7] = QColor(QStringLiteral("#f0c475"));
            row.backgrounds[7] = QColor(QStringLiteral("#4a3e28"));
        }
        row.text = QStringList{
            QString::number(tid), titleStr, ctrlStr, sysStr,
            QString::number(enrolledCount), QString::number(tournament->getMaxPlayers()),
            QString::number(matchCount), statusStr
        };
        row.values = QVector<QVariant>{
            tid, titleStr, ctrlStr, sysStr,
            enrolledCount, tournament->getMaxPlayers(), matchCount, statusStr
        };
        rows.push_back(row);
    }

    tournamentsTab.model->resetRows(tournamentHeaders(), rows);
    configureFixedTable(tournamentsTab.view, {65, 260, 115, 200, 105, 115, 85, 150});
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
        system = std::make_shared<RoundRobinSystem>(dialog.circlesCount(), dialog.alternateColors());
    } else if (dialog.system() == 1) {
        system = std::make_shared<SwissSystem>(dialog.swissRounds(), dialog.avoidRematches());
    } else {
        system = std::make_shared<KnockoutSystem>(dialog.hasThirdPlaceMatch());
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

void editTournamentTitle(MainWindow &window, chessClub &club, int tournamentId)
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

    if (tournament->isArchived()) {
        QMessageBox::warning(&window,
                             QStringLiteral("Редактирование невозможно"),
                             QStringLiteral("Нельзя редактировать турнир, который находится в архиве."));
        return;
    }

    QDialog dialog(&window);
    dialog.setWindowTitle(QStringLiteral("Редактировать турнир · ID %1").arg(tournamentId));
    dialog.resize(440, 155);

    auto *layout = makeOwned<QVBoxLayout>(&dialog);
    auto *form = makeManaged<QFormLayout>();
    auto *titleEdit = makeOwned<QLineEdit>(&dialog, toQString(tournament->getTitle()));
    titleEdit->setPlaceholderText(QStringLiteral("Название турнира"));
    form->addRow(QStringLiteral("Название:"), titleEdit);
    layout->addLayout(form);

    auto *btnRow = makeManaged<QHBoxLayout>();
    btnRow->addStretch();
    auto *saveBtn = makeOwned<QPushButton>(&dialog, QStringLiteral("Сохранить"));
    auto *cancelBtn = makeOwned<QPushButton>(&dialog, QStringLiteral("Отмена"));
    saveBtn->setDefault(true);
    btnRow->addWidget(saveBtn);
    btnRow->addWidget(cancelBtn);
    layout->addLayout(btnRow);

    QObject::connect(cancelBtn, &QPushButton::clicked, &dialog, &QDialog::reject);
    QObject::connect(saveBtn, &QPushButton::clicked, &dialog, [&dialog, titleEdit]() {
        if (titleEdit->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dialog,
                                 QStringLiteral("Проверка данных"),
                                 QStringLiteral("Название турнира не должно быть пустым."));
            return;
        }
        dialog.accept();
    });

    prepareSpinAndEditWidgets(&dialog);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    try {
        const QString newTitle = titleEdit->text().trimmed();
        tournament->setTitle(newTitle.toStdString());
        window.logAction(QStringLiteral("изменено название турнира ID=%1 («%2»)")
                             .arg(tournamentId)
                             .arg(newTitle));
        window.autoPersist();
        window.refreshAll();
        window.statusBar()->showMessage(
            QStringLiteral("Название турнира ID %1 обновлено: %2").arg(tournamentId).arg(newTitle),
            4000);
    } catch (const ChessException &e) {
        QMessageBox::warning(&window, QStringLiteral("Ошибка"), e.what());
    }
}

void finishTournament(MainWindow &window, const chessClub &club, QSet<int> &finishedTournaments, int tournamentId)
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

    confirmFormRoster(window, &window, finishedTournaments, tournamentId, tournament);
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

    EnrollDialogWidgets ui{&dialog, headerLabel, currentList, combo, enrollBtn, withdrawBtn};
    auto refreshLists = [&club, &finishedTournaments, tournamentId, tournament, &ui]() {
        rebuildEnrollLists(club, finishedTournaments, tournamentId, tournament, ui);
    };
    refreshLists();

    QObject::connect(enrollBtn, &QPushButton::clicked, &dialog,
                     [&window, &club, &dialog, &finishedTournaments, tournamentId, combo, refreshLists]() {
        if (finishedTournaments.contains(tournamentId) || combo->count() == 0) {
            return;
        }
        const int playerId = combo->currentData().toInt();
        if (club.tournamentsService().enrollPlayer(tournamentId, playerId)) {
            window.logAction(QStringLiteral("запись игрока %1 на турнир %2").arg(playerId).arg(tournamentId));
            window.autoPersist();
            window.refreshAll();
            refreshLists();
            window.statusBar()->showMessage(QStringLiteral("Игрок ID %1 записан.").arg(playerId), 4000);
        } else {
            QMessageBox::warning(&dialog, QStringLiteral("Запись на турнир"),
                                 QStringLiteral("Не удалось: достигнуто обязательное число участников или игрок уже записан."));
        }
    });

    QObject::connect(withdrawBtn, &QPushButton::clicked, &dialog,
                     [&window, &club, &finishedTournaments, tournamentId, currentList, refreshLists]() {
        if (finishedTournaments.contains(tournamentId) || !currentList->currentItem()) {
            return;
        }
        const int playerId = currentList->currentItem()->data(Qt::UserRole).toInt();
        if (club.tournamentsService().withdrawPlayer(tournamentId, playerId)) {
            window.logAction(QStringLiteral("снятие игрока %1 с турнира %2").arg(playerId).arg(tournamentId));
            window.autoPersist();
            window.refreshAll();
            refreshLists();
            window.statusBar()->showMessage(QStringLiteral("Игрок снят."), 4000);
        }
    });

    QObject::connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
}

void setManualTournamentMatchResult(MainWindow &window,
                                    const chessClub &club,
                                    QWidget *parent,
                                    int tournamentId,
                                    int matchId)
{
    auto tournament = club.findEventById(tournamentId);
    auto match = club.findMatchById(matchId);
    if (!tournament || !match) {
        QMessageBox::information(parent, QStringLiteral("Партия"), QStringLiteral("Партия не найдена."));
        return;
    }
    if (match->getResult().isPlayed()) {
        QMessageBox::information(parent, QStringLiteral("Партия"),
                                 QStringLiteral("Эта партия уже завершена (%1).")
                                     .arg(QString::fromStdString(match->getResult().toDetailedString())));
        return;
    }

    ResultDialog resDlg(parent);
    if (resDlg.exec() != QDialog::Accepted) {
        return;
    }

    const auto res = static_cast<MatchResult::Result>(resDlg.result());
    const auto reason = static_cast<MatchResult::Reason>(resDlg.reason());
    if (res == MatchResult::Result::NotPlayed) {
        return;
    }

    match->setGame(nullptr);
    match->setResult(res, reason);

    window.logAction(QStringLiteral("вручную указан результат партии ID=%1 (%2)")
                         .arg(matchId)
                         .arg(QString::fromStdString(match->getResult().toDetailedString())));

    if (isTournamentCompleted(tournament) && !eloAppliedTournaments().contains(tournamentId)) {
        applyTournamentEloIfCompleted(tournament);
        window.logAction(QStringLiteral("начислен/списан ELO за завершение турнира ID=%1").arg(tournamentId));
    }

    window.autoPersist();
    window.refreshAll();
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
    standingsTable->setColumnCount(7);
    standingsTable->setHorizontalHeaderLabels({
        QStringLiteral("Место"), QStringLiteral("Шахматист"), QStringLiteral("Рейтинг"),
        QStringLiteral("До → После"), QStringLiteral("Изменение"), QStringLiteral("Очки"),
        QStringLiteral("В / Н / П")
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
    auto *changeTimeBtn = makeOwned<QPushButton>(matchesPage, QStringLiteral("Изменить время"));
    auto *setManualResultBtn = makeOwned<QPushButton>(matchesPage, QStringLiteral("Указать результат"));
    matchesBtnRow->addWidget(drawBtn);
    matchesBtnRow->addWidget(changeTimeBtn);
    matchesBtnRow->addWidget(setManualResultBtn);
    matchesBtnRow->addStretch();
    matchesLayout->addLayout(matchesBtnRow);
    subTabs->addTab(matchesPage, QStringLiteral("Партии"));

    auto *bracketPage = makeOwned<QWidget>(subTabs);
    auto *bracketOuter = makeOwned<QVBoxLayout>(bracketPage);
    auto *bracketScroll = makeOwned<QScrollArea>(bracketPage);
    bracketScroll->setWidgetResizable(false);
    bracketScroll->setFrameShape(QFrame::NoFrame);
    bracketScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    bracketScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    auto *bracketCanvas = makeManaged<QWidget>();
    bracketCanvas->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    auto *bracketColumnsLayout = makeOwned<QHBoxLayout>(bracketCanvas);
    bracketColumnsLayout->setSizeConstraint(QLayout::SetFixedSize);
    bracketColumnsLayout->setSpacing(24);
    bracketColumnsLayout->setContentsMargins(12, 12, 12, 12);
    bracketScroll->setWidget(bracketCanvas);
    bracketOuter->addWidget(bracketScroll, 1);
    subTabs->addTab(bracketPage, QStringLiteral("Сетка"));

    auto *playersPage = makeOwned<QWidget>(subTabs);
    auto *playersLayout = makeOwned<QVBoxLayout>(playersPage);
    auto *playersTable = makeOwned<QTableWidget>(playersPage);
    playersTable->setColumnCount(2);
    playersTable->setHorizontalHeaderLabels({
        QStringLiteral("ID"), QStringLiteral("ФИО")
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

    auto *infoPage = makeOwned<QWidget>(subTabs);
    auto *infoLayout = makeOwned<QVBoxLayout>(infoPage);
    auto *detailsTable = makeOwned<QTableWidget>(infoPage);
    detailsTable->setColumnCount(2);
    detailsTable->setHorizontalHeaderLabels({
        QStringLiteral("Параметр"), QStringLiteral("Значение")
    });
    detailsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    detailsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    detailsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    detailsTable->verticalHeader()->setVisible(false);
    infoLayout->addWidget(detailsTable, 1);
    subTabs->addTab(infoPage, QStringLiteral("О турнире"));

    TournamentInfoWidgets ui{
        &dialog, summaryLabel, standingsTable, matchesTable,
        bracketCanvas, bracketColumnsLayout, playersTable, detailsTable,
        managePlayersBtn, formRosterBtn, drawBtn, changeTimeBtn, setManualResultBtn
    };

    auto reloadView = [&window, &ui, &finishedTournaments, tournamentId, tournament]() {
        refreshTournamentInfoDialog(window, ui, finishedTournaments, tournamentId, tournament);
    };
    reloadView();

    QObject::connect(drawBtn, &QPushButton::clicked, &dialog,
                     [&window, &club, &dialog, &finishedTournaments, tournamentId, tournament, reloadView]() {
        runDrawAction(window, club, &dialog, finishedTournaments, tournamentId, tournament);
        reloadView();
    });

    QObject::connect(changeTimeBtn, &QPushButton::clicked, &dialog,
                     [&window, &club, &dialog, tournamentId, tournament, matchesTable, reloadView]() {
        const int row = matchesTable->currentRow();
        if (row < 0 || !matchesTable->item(row, 0)) {
            QMessageBox::information(&dialog, QStringLiteral("Партия"), QStringLiteral("Выберите партию в таблице."));
            return;
        }
        const int matchId = matchesTable->item(row, 0)->data(Qt::UserRole).toInt();
        changeMatchTimeAction(window, club, &dialog, tournamentId, tournament, matchId);
        reloadView();
    });

    QObject::connect(matchesTable, &QTableWidget::itemSelectionChanged, &dialog,
                     [setManualResultBtn, changeTimeBtn, matchesTable, tournament]() {
        const int row = matchesTable->currentRow();
        bool canSet = false;
        if (row >= 0 && matchesTable->item(row, 0)) {
            const int matchId = matchesTable->item(row, 0)->data(Qt::UserRole).toInt();
            for (const auto &m : tournament->getMatches()) {
                if (m && m->getId() == matchId && !m->getResult().isPlayed()) {
                    canSet = true;
                    break;
                }
            }
        }
        setManualResultBtn->setEnabled(canSet);
        if (changeTimeBtn) {
            changeTimeBtn->setEnabled(canSet);
        }
    });

    QObject::connect(setManualResultBtn, &QPushButton::clicked, &dialog,
                     [&window, &club, &dialog, tournamentId, matchesTable, reloadView]() {
        const int row = matchesTable->currentRow();
        if (row < 0 || !matchesTable->item(row, 0)) {
            QMessageBox::information(&dialog, QStringLiteral("Партия"), QStringLiteral("Выберите партию в таблице."));
            return;
        }
        const int matchId = matchesTable->item(row, 0)->data(Qt::UserRole).toInt();
        setManualTournamentMatchResult(window, club, &dialog, tournamentId, matchId);
        reloadView();
    });

    QObject::connect(matchesTable, &QTableWidget::doubleClicked, &dialog,
                     [&window, &club, &dialog, tournamentId, matchesTable, reloadView](const QModelIndex &index) {
        if (!index.isValid() || !matchesTable->item(index.row(), 0)) {
            return;
        }
        const int matchId = matchesTable->item(index.row(), 0)->data(Qt::UserRole).toInt();
        openTournamentMatch(window, club, &dialog, tournamentId, matchId);
        reloadView();
    });

    QObject::connect(managePlayersBtn, &QPushButton::clicked, &dialog,
                     [&window, &club, &finishedTournaments, tournamentId, reloadView]() {
        enrollPlayer(window, club, finishedTournaments, tournamentId);
        reloadView();
    });

    QObject::connect(formRosterBtn, &QPushButton::clicked, &dialog,
                     [&window, &dialog, &finishedTournaments, tournamentId, tournament, reloadView]() {
        confirmFormRoster(window, &dialog, finishedTournaments, tournamentId, tournament);
        reloadView();
    });

    auto *closeRow = makeManaged<QHBoxLayout>();
    auto *closeBtn = makeOwned<QPushButton>(&dialog, QStringLiteral("Закрыть"));
    closeRow->addStretch();
    closeRow->addWidget(closeBtn);
    mainLayout->addLayout(closeRow);
    QObject::connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}

}
