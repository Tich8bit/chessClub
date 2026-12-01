#include "mainwindow.h"

#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QCalendarWidget>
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
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMenuBar>
#include <QMessageBox>
#include <QMetaObject>
#include <QPalette>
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
#include <QVBoxLayout>
#include <QVector>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "chestablemodel.h"
#include "chessClub.h"
#include "coach.h"
#include "dialogs.h"
#include "elo.h"
#include "exceptions/exception.h"
#include "files.h"
#include "gamedialog.h"
#include "match.h"
#include "matchResult.h"
#include "player.h"
#include "schedulevalidator.h"
#include "tournament.h"
#include "tournamentSystem.h"
#include "trainingSession.h"

namespace {

template <typename T, typename Parent, typename... Args>
T *makeOwned(Parent *parent, Args &&...args)
{
    auto ptr = std::make_unique<T>(std::forward<Args>(args)..., parent);
    return ptr.release();
}

template <typename T, typename... Args>
T *makeManaged(Args &&...args)
{
    auto ptr = std::make_unique<T>(std::forward<Args>(args)...);
    return ptr.release();
}

QTableWidgetItem *makeTableItem(const QString &text)
{
    return makeManaged<QTableWidgetItem>(text);
}

QString timeControlName(Tournament::TimeControl control)
{
    switch (control) {
    case Tournament::TimeControl::Blitz:   return "Блиц";
    case Tournament::TimeControl::Rapid:   return "Рапид";
    case Tournament::TimeControl::Classic: return "Классика";
    }
    return "?";
}

Elo::Discipline disciplineForControl(Tournament::TimeControl control)
{
    switch (control) {
    case Tournament::TimeControl::Blitz:   return Elo::Discipline::Blitz;
    case Tournament::TimeControl::Rapid:   return Elo::Discipline::Rapid;
    case Tournament::TimeControl::Classic: return Elo::Discipline::Classical;
    }
    return Elo::Discipline::Classical;
}

int getRatingByDiscipline(const Ratings &ratings, Elo::Discipline discipline)
{
    using enum Elo::Discipline;
    switch (discipline) {
    case Rapid:     return ratings.getRapid();
    case Blitz:     return ratings.getBlitz();
    case Classical:
    default:        return ratings.getClassical();
    }
}

Ratings applyDeltaByDiscipline(const Ratings &ratings, Elo::Discipline discipline, int delta)
{
    using enum Elo::Discipline;
    auto clampRating = [](int val) { return std::clamp(val, 0, 3000); };

    int classical = ratings.getClassical();
    int rapid = ratings.getRapid();
    int blitz = ratings.getBlitz();

    switch (discipline) {
    case Rapid:     rapid = clampRating(rapid + delta); break;
    case Blitz:     blitz = clampRating(blitz + delta); break;
    case Classical: classical = clampRating(classical + delta); break;
    }

    return Ratings(classical, rapid, blitz);
}

QString formattedResultWithReason(const MatchResult &res)
{
    if (!res.isPlayed()) {
        return "—";
    }

    QString base;
    switch (res.getResult()) {
    case MatchResult::Result::WhiteWin: base = "победа белых"; break;
    case MatchResult::Result::BlackWin: base = "победа чёрных"; break;
    case MatchResult::Result::Draw:     base = "ничья"; break;
    default: {
        const QString detailed = QString::fromStdString(res.toDetailedString()).trimmed();
        return detailed.isEmpty() ? QString("завершена") : detailed;
    }
    }

    QString reason = QString::fromStdString(res.reasonToString()).trimmed();
    if (reason.isEmpty()) {
        const QString detailed = QString::fromStdString(res.toDetailedString()).trimmed();
        const int openIdx = detailed.indexOf('(');
        const int closeIdx = detailed.lastIndexOf(')');
        if (openIdx >= 0 && closeIdx > openIdx + 1) {
            reason = detailed.mid(openIdx + 1, closeIdx - openIdx - 1).trimmed();
        }
    }
    if (reason.isEmpty()) {
        reason = "мат / по правилам игры";
    }

    return QString("%1 · причина: %2").arg(base, reason);
}

void ensureMatchHasReason(const std::shared_ptr<Match> &match)
{
    Q_UNUSED(match);
}

QString matchResultLabel(const Match &match)
{
    return formattedResultWithReason(match.getResult());
}

QString matchStatusLabel(const Match &match)
{
    if (match.getResult().isPlayed()) {
        return QString("Сыграна (%1)").arg(formattedResultWithReason(match.getResult()));
    }
    return "Не сыграна";
}

bool isWeekendDate(const QDate &date)
{
    const int dow = date.dayOfWeek();
    return dow == Qt::Saturday || dow == Qt::Sunday;
}

constexpr auto STATE_FILE  = "club.txt";
constexpr auto LOG_FILE    = "journal.log";
constexpr auto REPORT_FILE = "report.txt";

QMap<int, Tournament::TimeControl> &standaloneMatchControls()
{
    static QMap<int, Tournament::TimeControl> map;
    return map;
}

QSet<int> &formedTrainings()
{
    static QSet<int> set;
    return set;
}

QSet<int> &eloAppliedTournaments()
{
    static QSet<int> set;
    return set;
}

std::time_t toLocalEpoch(int y, int m, int d, int hh, int mm, int ss = 0)
{
    std::tm tmVal{};
    tmVal.tm_year = y - 1900;
    tmVal.tm_mon = m - 1;
    tmVal.tm_mday = d;
    tmVal.tm_hour = hh;
    tmVal.tm_min = mm;
    tmVal.tm_sec = ss;
    tmVal.tm_isdst = -1;
    return std::mktime(&tmVal);
}

bool parseDateTimeString(const std::string &s, std::time_t &outStart, QDate &outDate, QTime &outTime)
{
    int d = 0, mo = 0, y = 0, hh = 0, mm = 0, ss = 0;
    if (std::sscanf(s.c_str(), "%d.%d.%d %d:%d:%d", &d, &mo, &y, &hh, &mm, &ss) >= 5) {
        outStart = toLocalEpoch(y, mo, d, hh, mm, 0);
        outDate = QDate(y, mo, d);
        outTime = QTime(hh, mm);
        return outDate.isValid() && outTime.isValid();
    }
    return false;
}

bool parseTrainingSchedule(const TrainingSession &tr, std::time_t &outStart, std::time_t &outEnd,
                           QDate &outDate, QTime &outStartTime, QTime &outEndTime)
{
    const QString topic = QString::fromStdString(std::string(tr.getTopic()));
    const int openIdx = topic.indexOf('[');
    const int closeIdx = openIdx >= 0 ? topic.indexOf(']', openIdx + 1) : -1;
    if (openIdx < 0 || closeIdx < 0) {
        return false;
    }

    const std::string inside = topic.mid(openIdx + 1, closeIdx - openIdx - 1).toStdString();
    if (!parseDateTimeString(inside + ":00", outStart, outDate, outStartTime)) {
        return false;
    }

    const int durMin = std::max(15, tr.getDurationMinutes());
    outEnd = outStart + static_cast<std::time_t>(durMin) * 60;
    outEndTime = outStartTime.addSecs(durMin * 60);
    return true;
}

int estimatedMatchDurationMin(Tournament::TimeControl ctrl)
{
    switch (ctrl) {
    case Tournament::TimeControl::Blitz:   return 15;
    case Tournament::TimeControl::Rapid:   return 30;
    case Tournament::TimeControl::Classic: return 90;
    }
    return 30;
}

QDate mondayOfWeek(const QDate &d)
{
    if (!d.isValid()) {
        return QDate::currentDate().addDays(-(QDate::currentDate().dayOfWeek() - 1));
    }
    return d.addDays(-(d.dayOfWeek() - 1));
}

QString stateDirectory()
{
    const QStringList candidates = {"club.txt", "../club.txt", "../../club.txt"};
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

void prepareSpinAndEditWidgets(QWidget *root)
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

void configureFixedTableView(QTableView *view, const QVector<int> &widths)
{
    if (!view || !view->horizontalHeader()) {
        return;
    }
    auto *header = view->horizontalHeader();
    header->setStretchLastSection(false);
    header->setSectionsMovable(false);
    view->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    view->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    for (int col = 0; col < widths.size(); ++col) {
        header->setSectionResizeMode(col, QHeaderView::Fixed);
        view->setColumnWidth(col, widths[col]);
    }
}

void configureFixedTableWidget(QTableWidget *table, const QVector<int> &widths)
{
    if (!table || !table->horizontalHeader()) {
        return;
    }
    auto *header = table->horizontalHeader();
    header->setStretchLastSection(false);
    header->setSectionsMovable(false);
    table->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    table->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    for (int col = 0; col < widths.size(); ++col) {
        header->setSectionResizeMode(col, QHeaderView::Fixed);
        table->setColumnWidth(col, widths[col]);
    }
}

bool isKnockoutTournament(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament || !tournament->getSystem()) {
        return false;
    }
    const QString sysName = QString::fromStdString(tournament->getSystem()->getName()).toLower();
    return sysName.contains("knockout") || sysName.contains("олимп")
        || sysName.contains("плей-офф") || sysName.contains("выбыван");
}

bool isSwissTournament(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament || !tournament->getSystem()) {
        return false;
    }
    const QString sysName = QString::fromStdString(tournament->getSystem()->getName()).toLower();
    return sysName.contains("swiss") || sysName.contains("швейц");
}

bool isRoundRobinTournament(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament || !tournament->getSystem()) {
        return false;
    }
    return !isKnockoutTournament(tournament) && !isSwissTournament(tournament);
}

int swissTargetRounds(const std::shared_ptr<Tournament> &tournament, int playerCount)
{
    Q_UNUSED(tournament);
    if (playerCount < 2) {
        return 0;
    }
    const int maxPossibleRounds = std::max(1, playerCount - 1);
    const int autoRounds = std::max(1, static_cast<int>(std::ceil(std::log2(static_cast<double>(playerCount)))));
    return std::min(autoRounds, maxPossibleRounds);
}

qint64 unorderedPairKey(int a, int b)
{
    const int lo = std::min(a, b);
    const int hi = std::max(a, b);
    return (static_cast<qint64>(lo) << 32) | static_cast<qint64>(hi & 0xffffffff);
}

struct SwissEntry {
    int id = -1;
    double points = 0.0;
    int rating = 0;
};

int selectSwissOpponent(const QVector<SwissEntry> &ranked, int startIdx,
                        const QSet<int> &pairedIds, const QSet<qint64> &existingUnordered)
{
    const int a = ranked[startIdx].id;
    int bestIdx = -1;
    double bestScoreDiff = 1e9;
    int bestRatingDiff = 1 << 30;

    for (int j = startIdx + 1; j < ranked.size(); ++j) {
        const int b = ranked[j].id;
        if (pairedIds.contains(b) || existingUnordered.contains(unorderedPairKey(a, b))) {
            continue;
        }
        const double scoreDiff = std::abs(ranked[startIdx].points - ranked[j].points);
        const int ratingDiff = std::abs(ranked[startIdx].rating - ranked[j].rating);
        if (scoreDiff < bestScoreDiff || (scoreDiff == bestScoreDiff && ratingDiff < bestRatingDiff)) {
            bestScoreDiff = scoreDiff;
            bestRatingDiff = ratingDiff;
            bestIdx = j;
        }
    }
    return bestIdx;
}

QPair<int, int> orientPairByBalance(int a, int b, const QMap<int, int> &colorBalance, int roundSalt)
{
    const int balA = colorBalance.value(a, 0);
    const int balB = colorBalance.value(b, 0);
    if (balA < balB) {
        return qMakePair(a, b);
    }
    if (balB < balA) {
        return qMakePair(b, a);
    }
    return ((roundSalt % 2) == 1) ? qMakePair(b, a) : qMakePair(a, b);
}

struct CalEvent {
    int kind = 1; // 1 = турнирная партия, 2 = партия вне турнира, 3 = тренировка
    int id = -1;
    QDate date;
    QTime startTime;
    QTime endTime;
    QString title;
    QString subtitle;
    bool muted = false;
    QVector<int> memberIds;
};

QVector<QVector<QPair<int, int>>> buildRoundRobinSchedule(const QVector<int> &playerIds)
{
    QVector<QVector<QPair<int, int>>> rounds;
    if (playerIds.size() < 2) {
        return rounds;
    }

    QVector<int> ring = playerIds;
    const bool hasBye = (ring.size() % 2 != 0);
    if (hasBye) {
        ring.push_back(-1);
    }

    const int n = ring.size();
    const int numRounds = n - 1;
    const int half = n / 2;

    for (int r = 0; r < numRounds; ++r) {
        QVector<QPair<int, int>> roundPairs;
        for (int i = 0; i < half; ++i) {
            const int a = ring[i];
            const int b = ring[n - 1 - i];
            if (a <= 0 || b <= 0 || a == b) {
                continue;
            }
            const bool swapColors = (i == 0) ? ((r % 2) == 1) : (((r + i) % 2) == 1);
            roundPairs.push_back(swapColors ? qMakePair(b, a) : qMakePair(a, b));
        }
        if (!roundPairs.isEmpty()) {
            rounds.push_back(roundPairs);
        }

        const int last = ring.last();
        for (int i = n - 1; i > 1; --i) {
            ring[i] = ring[i - 1];
        }
        ring[1] = last;
    }

    return rounds;
}

QVector<QVector<std::shared_ptr<Match>>> splitTournamentStages(
    const std::shared_ptr<Tournament> &tournament,
    const QVector<std::shared_ptr<Match>> &validMatches)
{
    QVector<QVector<std::shared_ptr<Match>>> stages;
    if (validMatches.isEmpty()) {
        return stages;
    }

    if (isKnockoutTournament(tournament)) {
        int expectedSize = 1;
        if (tournament && tournament->getParticipants().size() >= 2) {
            const int n = static_cast<int>(tournament->getParticipants().size());
            int p = 2;
            while (p * 2 <= n) {
                p *= 2;
            }
            expectedSize = std::max(1, p / 2);
        } else {
            int p = 1;
            while (p * 2 <= validMatches.size()) {
                p *= 2;
            }
            expectedSize = std::max(1, p);
        }

        int idx = 0;
        while (idx < validMatches.size()) {
            const int take = std::min(expectedSize, static_cast<int>(validMatches.size()) - idx);
            QVector<std::shared_ptr<Match>> stage;
            for (int k = 0; k < take; ++k, ++idx) {
                stage.push_back(validMatches[idx]);
            }
            stages.push_back(stage);
            expectedSize = std::max(1, expectedSize / 2);
        }
        return stages;
    }

    if (isRoundRobinTournament(tournament) || isSwissTournament(tournament)) {
        QVector<std::shared_ptr<Match>> currentRound;
        QSet<int> busyPlayers;

        for (const auto &m : validMatches) {
            const int wId = (m && m->getWhitePlayer()) ? m->getWhitePlayer()->getId() : -1;
            const int bId = (m && m->getBlackPlayer()) ? m->getBlackPlayer()->getId() : -1;

            if (!currentRound.isEmpty()
                && ((wId > 0 && busyPlayers.contains(wId)) || (bId > 0 && busyPlayers.contains(bId)))) {
                stages.push_back(currentRound);
                currentRound.clear();
                busyPlayers.clear();
            }

            currentRound.push_back(m);
            if (wId > 0) busyPlayers.insert(wId);
            if (bId > 0) busyPlayers.insert(bId);
        }

        if (!currentRound.isEmpty()) {
            stages.push_back(currentRound);
        }
        return stages;
    }

    const int nPlayers = static_cast<int>(tournament ? tournament->getParticipants().size() : 0);
    const int stageChunk = std::max(1, nPlayers / 2);
    int idx = 0;
    while (idx < validMatches.size()) {
        const int take = std::min(stageChunk, static_cast<int>(validMatches.size()) - idx);
        QVector<std::shared_ptr<Match>> stage;
        for (int k = 0; k < take; ++k, ++idx) {
            stage.push_back(validMatches[idx]);
        }
        stages.push_back(stage);
    }
    return stages;
}

QVector<QPair<int, int>> generateDrawPairs(const std::shared_ptr<Tournament> &tournament)
{
    QVector<QPair<int, int>> pairs;
    if (!tournament) {
        return pairs;
    }

    QVector<std::shared_ptr<Player>> players;
    for (const auto &member : tournament->getParticipants()) {
        auto player = std::dynamic_pointer_cast<Player>(member);
        if (player && !player->isArchived()) {
            players.push_back(player);
        }
    }
    if (players.size() < 2) {
        return pairs;
    }

    QVector<std::shared_ptr<Match>> validMatches;
    for (const auto &m : tournament->getMatches()) {
        if (m && m->getWhitePlayer() && m->getBlackPlayer()) {
            validMatches.push_back(m);
        }
    }

    for (const auto &m : validMatches) {
        if (!m->getResult().isPlayed()) {
            return pairs;
        }
    }

    QSet<qint64> existingUnordered;
    QMap<int, int> colorBalance;
    for (const auto &p : players) {
        colorBalance[p->getId()] = 0;
    }

    for (const auto &m : validMatches) {
        const int wId = m->getWhitePlayer()->getId();
        const int bId = m->getBlackPlayer()->getId();
        existingUnordered.insert(unorderedPairKey(wId, bId));
        colorBalance[wId] = colorBalance.value(wId, 0) + 1;
        colorBalance[bId] = colorBalance.value(bId, 0) - 1;
    }

    if (isKnockoutTournament(tournament)) {
        QVector<std::shared_ptr<Player>> seeded = players;
        std::sort(seeded.begin(), seeded.end(),
                  [](const std::shared_ptr<Player> &lhs, const std::shared_ptr<Player> &rhs) {
                      return lhs->getRatings().getClassical() > rhs->getRatings().getClassical();
                  });

        if (validMatches.isEmpty()) {
            const int n = seeded.size();
            const int half = n / 2;
            for (int i = 0; i < half; ++i) {
                pairs.push_back(qMakePair(seeded[i]->getId(), seeded[n - 1 - i]->getId()));
            }
            return pairs;
        }

        const auto stages = splitTournamentStages(tournament, validMatches);
        if (stages.isEmpty()) {
            return pairs;
        }
        const auto &lastStage = stages.last();
        if (lastStage.size() < 2) {
            return pairs;
        }

        QVector<int> winners;
        for (const auto &m : lastStage) {
            const int wId = m->getWhitePlayer()->getId();
            const int bId = m->getBlackPlayer()->getId();
            const double ws = m->getResult().getWhiteScore();
            const double bs = m->getResult().getBlackScore();
            if (ws > bs) {
                winners.push_back(wId);
            } else if (bs > ws) {
                winners.push_back(bId);
            } else {
                const auto wIt = std::find_if(seeded.begin(), seeded.end(),
                    [wId](const std::shared_ptr<Player> &p) { return p->getId() == wId; });
                const auto bIt = std::find_if(seeded.begin(), seeded.end(),
                    [bId](const std::shared_ptr<Player> &p) { return p->getId() == bId; });
                const int wRating = (wIt != seeded.end()) ? (*wIt)->getRatings().getClassical() : 0;
                const int bRating = (bIt != seeded.end()) ? (*bIt)->getRatings().getClassical() : 0;
                winners.push_back(wRating >= bRating ? wId : bId);
            }
        }

        if (winners.size() >= 2) {
            for (int i = 0; i + 1 < winners.size(); i += 2) {
                const int a = winners[i];
                const int b = winners[i + 1];
                if (a != b && !existingUnordered.contains(unorderedPairKey(a, b))) {
                    pairs.push_back(qMakePair(a, b));
                }
            }
        }
        return pairs;
    }

    if (isSwissTournament(tournament)) {
        const int targetRounds = swissTargetRounds(tournament, static_cast<int>(players.size()));
        const int completedRounds = static_cast<int>(splitTournamentStages(tournament, validMatches).size());
        if (completedRounds >= targetRounds) {
            return pairs;
        }

        QVector<SwissEntry> ranked;
        ranked.reserve(players.size());
        QMap<int, int> playerRating;
        for (const auto &p : players) {
            playerRating[p->getId()] = p->getRatings().getClassical();
        }

        const auto standings = tournament->getStandings(true);
        QSet<int> seenIds;
        for (const auto &st : standings) {
            if (st.player && playerRating.contains(st.player->getId()) && !seenIds.contains(st.player->getId())) {
                ranked.push_back({st.player->getId(), st.points, playerRating[st.player->getId()]});
                seenIds.insert(st.player->getId());
            }
        }
        for (const auto &p : players) {
            if (!seenIds.contains(p->getId())) {
                ranked.push_back({p->getId(), 0.0, p->getRatings().getClassical()});
            }
        }

        std::stable_sort(ranked.begin(), ranked.end(),
                         [](const SwissEntry &lhs, const SwissEntry &rhs) {
                             if (lhs.points != rhs.points) {
                                 return lhs.points > rhs.points;
                             }
                             return lhs.rating > rhs.rating;
                         });

        QSet<int> pairedIds;
        for (int i = 0; i < ranked.size(); ++i) {
            const int a = ranked[i].id;
            if (pairedIds.contains(a)) {
                continue;
            }

            const int bestIdx = selectSwissOpponent(ranked, i, pairedIds, existingUnordered);
            if (bestIdx >= 0) {
                const int b = ranked[bestIdx].id;
                pairedIds.insert(a);
                pairedIds.insert(b);
                pairs.push_back(orientPairByBalance(a, b, colorBalance, completedRounds + static_cast<int>(pairs.size())));
            }
        }

        return pairs;
    }

    QVector<int> playerIds;
    playerIds.reserve(players.size());
    for (const auto &p : players) {
        playerIds.push_back(p->getId());
    }

    const auto rounds = buildRoundRobinSchedule(playerIds);
    for (const auto &roundPairs : rounds) {
        QVector<QPair<int, int>> availableInRound;
        for (const auto &pr : roundPairs) {
            if (!existingUnordered.contains(unorderedPairKey(pr.first, pr.second))) {
                availableInRound.push_back(pr);
            }
        }
        if (!availableInRound.isEmpty()) {
            return availableInRound;
        }
    }

    return pairs;
}

bool isTournamentCompleted(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament) {
        return false;
    }

    QVector<std::shared_ptr<Match>> validMatches;
    for (const auto &m : tournament->getMatches()) {
        if (m && m->getWhitePlayer() && m->getBlackPlayer()) {
            validMatches.push_back(m);
        }
    }

    if (validMatches.isEmpty()) {
        return false;
    }

    for (const auto &m : validMatches) {
        if (!m->getResult().isPlayed()) {
            return false;
        }
    }

    if (isKnockoutTournament(tournament)) {
        const auto stages = splitTournamentStages(tournament, validMatches);
        if (!stages.isEmpty() && stages.last().size() == 1 && stages.size() > 1) {
            return true;
        }
    }

    if (isSwissTournament(tournament)) {
        const int playerCount = static_cast<int>(tournament->getParticipants().size());
        const int targetRounds = swissTargetRounds(tournament, playerCount);
        const int completedRounds = static_cast<int>(splitTournamentStages(tournament, validMatches).size());
        if (targetRounds > 0 && completedRounds >= targetRounds) {
            return true;
        }
    }

    return generateDrawPairs(tournament).isEmpty();
}

void applyTournamentEloIfCompleted(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament || !isTournamentCompleted(tournament)) {
        return;
    }

    const int tid = tournament->getId();
    if (eloAppliedTournaments().contains(tid)) {
        return;
    }

    QVector<std::shared_ptr<Player>> players;
    QMap<int, double> actualPoints;
    QMap<int, int> gamesPlayed;
    QMap<int, int> initialRating;

    const Elo::Discipline disc = disciplineForControl(tournament->getTimeControl());
    const int k = Elo::kFactor(static_cast<int>(tournament->getTimeControl()));

    for (const auto &member : tournament->getParticipants()) {
        auto player = std::dynamic_pointer_cast<Player>(member);
        if (!player) {
            continue;
        }
        players.push_back(player);
        actualPoints[player->getId()] = 0.0;
        gamesPlayed[player->getId()] = 0;
        initialRating[player->getId()] = getRatingByDiscipline(player->getRatings(), disc);
    }

    for (const auto &m : tournament->getMatches()) {
        if (!m || !m->getResult().isPlayed() || !m->getWhitePlayer() || !m->getBlackPlayer()) {
            continue;
        }
        const int wId = m->getWhitePlayer()->getId();
        const int bId = m->getBlackPlayer()->getId();
        if (actualPoints.contains(wId)) {
            actualPoints[wId] += m->getResult().getWhiteScore();
            gamesPlayed[wId] += 1;
        }
        if (actualPoints.contains(bId)) {
            actualPoints[bId] += m->getResult().getBlackScore();
            gamesPlayed[bId] += 1;
        }
    }

    for (const auto &p : players) {
        const int pid = p->getId();
        const int gp = gamesPlayed.value(pid, 0);
        if (gp <= 0) {
            continue;
        }

        const int rSelf = initialRating.value(pid, 1200);
        double expectedSum = 0.0;
        for (const auto &opp : players) {
            if (opp->getId() == pid) {
                continue;
            }
            const int rOpp = initialRating.value(opp->getId(), 1200);
            const double expScore = 1.0 / (1.0 + std::pow(10.0, (rOpp - rSelf) / 400.0));
            expectedSum += expScore;
        }

        const double scale = static_cast<double>(gp) / std::max(1, static_cast<int>(players.size()) - 1);
        const double expectedTotal = expectedSum * scale;
        const int delta = static_cast<int>(std::lround(k * (actualPoints.value(pid, 0.0) - expectedTotal)));

        p->setRatings(applyDeltaByDiscipline(p->getRatings(), disc, delta));
    }

    eloAppliedTournaments().insert(tid);
}

void createTestClub(ChessClub &club)
{
    auto p1 = std::make_shared<Player>(1, "Иван", "Иванов", "Иванович", Ratings(1200, 1250, 1300), 0, 0, 0);
    auto p2 = std::make_shared<Player>(2, "Пётр", "Петров", "Петрович", Ratings(1800, 1750, 1700), 0, 0, 0);
    auto c1 = std::make_shared<Coach>(3, "Тимофей", "Тренеров", "Тимофеевич",
                                      Ratings(2000, 1950, 1900), 0, 0, 0, 25,
                                      std::vector<Coach::Discipline>{
                                          Coach::Discipline::Classical,
                                          Coach::Discipline::Rapid
                                      });

    club.addPlayer(p1);
    club.addPlayer(p2);
    club.addPlayer(c1);

    auto system = std::make_shared<RoundRobinSystem>(1, true);
    auto tournament = std::make_shared<Tournament>(
        1, "Чемпионат", Tournament::TimeControl::Classic, system, 2);
    *tournament += p1;
    *tournament += p2;
    club.addEvent(tournament);

    auto training = std::make_shared<TrainingSession>(
        2, "Тактика и эндшпиль", "Связанные проходные [25.11.2026 17:00 · будни]", 90, c1);
    *training += p1;
    club.addEvent(training);

    auto match = std::make_shared<Match>(1, p1, p2, DateTime(1, 11, 2026, 14, 30, 0));
    match->setTournamentId(1);
    *tournament += match;
    club.addMatch(match);
}

} // namespace

MainWindow::MainWindow(const QString &clubName, QWidget *parent)
    : QMainWindow(parent)
    , _club(std::make_unique<ChessClub>(clubName.toStdString()))
    , _calendarWeekStart(mondayOfWeek(QDate::currentDate()))
{
    setWindowTitle(clubName.isEmpty() ? QStringLiteral("chessClub") : clubName);
    resize(1280, 720);

    buildUi();
    applyBlueTheme();
    refreshAll();

    statusBar()->showMessage(QString("Клуб: %1 · участников: %2")
                                 .arg(QString::fromStdString(std::string(_club->getName())))
                                 .arg(_club->getPlayerCount()));
}

MainWindow::MainWindow(QWidget *parent)
    : MainWindow(QStringLiteral("Гамбит"), parent)
{
}

MainWindow::~MainWindow() = default;

int MainWindow::startupChoice()
{
    QMessageBox box;
    box.setWindowTitle("chessClub");
    box.setText("Как начать работу?");
    box.setInformativeText("Тестовая система — готовые демо-данные.\n"
                           "Загрузка — прочитать club.txt.\n"
                           "Новый клуб — начать с пустого списка.");

    auto *testButton = box.addButton("Тестовая система", QMessageBox::AcceptRole);
    auto *loadButton = box.addButton("Загрузить club.txt", QMessageBox::ActionRole);
    auto *newButton = box.addButton("Новый клуб", QMessageBox::RejectRole);
    box.exec();

    if (box.clickedButton() == testButton) return 2;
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
        std::fprintf(stderr,
                     "CRITICAL SCHEDULE CONFLICT ON LOAD: %s\n",
                     first.reason.toUtf8().constData());
        std::fflush(stderr);
        std::abort();
    }
}

void MainWindow::applyStartup(int mode)
{
    _finishedTournaments.clear();
    _completedTrainings.clear();
    _cancelledTrainings.clear();
    formedTrainings().clear();
    eloAppliedTournaments().clear();
    standaloneMatchControls().clear();

    if (mode == 1) {
        try {
            auto loaded = std::make_unique<ChessClub>(std::string(_club->getName()));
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
            for (const auto &ev : _club->getEvents()) {
                if (auto tr = std::dynamic_pointer_cast<TrainingSession>(ev)) {
                    if (!tr->getParticipants().empty()) {
                        formedTrainings().insert(tr->getId());
                    }
                }
                if (auto t = std::dynamic_pointer_cast<Tournament>(ev)) {
                    if (isTournamentCompleted(t)) {
                        eloAppliedTournaments().insert(t->getId());
                    }
                }
            }
            autoPersist();
        } catch (const ChessException &e) {
            QMessageBox::warning(this, "Загрузка", e.what());
        }
    } else if (mode == 2) {
        createTestClub(*_club);
        _finishedTournaments.insert(1);
        formedTrainings().insert(2);
        autoPersist();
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
        auto tournament = _club->findTournamentById(match->getTournamentId());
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
            bool exists = false;
            for (const auto &p : tournament->getParticipants()) {
                if (p && p->getId() == pid) {
                    exists = true;
                    break;
                }
            }
            if (!exists && static_cast<int>(tournament->getParticipants().size()) < tournament->getMaxPlayers()) {
                if (auto member = _club->findPlayerById(pid)) {
                    *tournament += member;
                }
            }
        }
    }
}

void MainWindow::autoPersist()
{
    if (!_club) {
        return;
    }

    try {
        StorageManager::saveState(filePath(STATE_FILE).toStdString(), *_club);
        StorageManager::generateReport(filePath(REPORT_FILE).toStdString(), *_club);
    } catch (const ChessException &e) {
        statusBar()->showMessage(QString("Ошибка автосохранения: %1").arg(e.what()), 5000);
    }
}

bool MainWindow::isTournamentFinished(int tournamentId) const
{
    return _finishedTournaments.contains(tournamentId);
}

QString MainWindow::tournamentStatusLabel(int tournamentId) const
{
    if (auto t = _club ? _club->findTournamentById(tournamentId) : nullptr) {
        if (isTournamentCompleted(t)) {
            return QString("Завершён");
        }
    }
    return isTournamentFinished(tournamentId) ? QString("Сформирован") : QString("Набор состава");
}

bool MainWindow::isTrainingCompleted(int trainingId) const
{
    return _completedTrainings.contains(trainingId);
}

bool MainWindow::isTrainingCancelled(int trainingId) const
{
    return _cancelledTrainings.contains(trainingId);
}

QString MainWindow::trainingStatusLabel(int trainingId) const
{
    if (_completedTrainings.contains(trainingId)) {
        return "Завершена (+ELO)";
    }
    if (_cancelledTrainings.contains(trainingId)) {
        return "Отменена";
    }
    if (formedTrainings().contains(trainingId)) {
        return "Сформирована";
    }
    return "Набор состава";
}

QWidget *MainWindow::buildCalendarTab()
{
    auto *page = makeManaged<QWidget>();
    auto *rootLayout = makeOwned<QVBoxLayout>(page);
    rootLayout->setSpacing(6);
    rootLayout->setContentsMargins(6, 6, 6, 6);

    auto *topBar = makeManaged<QHBoxLayout>();
    topBar->setSpacing(6);

    auto *prevWeekBtn = makeOwned<QPushButton>(page, "◀ Неделя");
    auto *todayBtn = makeOwned<QPushButton>(page, "Сегодня");
    auto *nextWeekBtn = makeOwned<QPushButton>(page, "Неделя ▶");

    for (auto *btn : {prevWeekBtn, todayBtn, nextWeekBtn}) {
        btn->setStyleSheet(
            "QPushButton { padding: 5px 10px; min-height: 16px; border-radius: 8px; font-size: 12px; }");
    }

    auto *weekTitleLabel = makeOwned<QLabel>(page);
    weekTitleLabel->setObjectName("calendarWeekTitleLabel");
    weekTitleLabel->setStyleSheet("font-size: 13px; font-weight: 700; padding: 0 6px;");

    auto *kindCombo = makeOwned<QComboBox>(page);
    kindCombo->setObjectName("calendarKindCombo");
    kindCombo->addItem("Все события", 0);
    kindCombo->addItem("Турнирные партии", 1);
    kindCombo->addItem("Партии вне турнира", 2);
    kindCombo->addItem("Тренировки", 3);
    kindCombo->setStyleSheet("padding: 3px 8px; min-height: 22px; font-size: 12px;");

    auto *memberCombo = makeOwned<QComboBox>(page);
    memberCombo->setObjectName("calendarMemberCombo");
    memberCombo->addItem("Все участники", -1);
    memberCombo->setMinimumWidth(190);
    memberCombo->setStyleSheet("padding: 3px 8px; min-height: 22px; font-size: 12px;");

    auto *jumpDateEdit = makeOwned<QDateEdit>(page, QDate::currentDate());
    jumpDateEdit->setObjectName("calendarJumpDateEdit");
    jumpDateEdit->setCalendarPopup(true);
    jumpDateEdit->setDisplayFormat("dd.MM.yyyy");
    jumpDateEdit->setStyleSheet("padding: 3px 8px; min-height: 22px; font-size: 12px;");
    if (auto *cal = jumpDateEdit->calendarWidget()) {
        cal->setMaximumSize(300, 220);
        cal->setGridVisible(true);
    }

    auto *jumpLbl = makeOwned<QLabel>(page, "Перейти:");
    jumpLbl->setStyleSheet("font-size: 12px;");

    topBar->addWidget(prevWeekBtn);
    topBar->addWidget(todayBtn);
    topBar->addWidget(nextWeekBtn);
    topBar->addWidget(weekTitleLabel);
    topBar->addStretch();
    topBar->addWidget(jumpLbl);
    topBar->addWidget(jumpDateEdit);
    topBar->addWidget(kindCombo);
    topBar->addWidget(memberCombo);
    rootLayout->addLayout(topBar);

    auto *legendBar = makeManaged<QHBoxLayout>();
    legendBar->setSpacing(10);
    legendBar->setContentsMargins(2, 0, 2, 0);

    auto addLegendItem = [page, legendBar](const QString &hexColor, const QString &borderHex, const QString &labelText) {
        auto *swatch = makeOwned<QWidget>(page);
        swatch->setFixedSize(12, 12);
        swatch->setStyleSheet(QString(
            "background-color: %1; border: 1px solid %2; border-radius: 3px;")
            .arg(hexColor, borderHex));
        auto *lbl = makeOwned<QLabel>(page, labelText);
        lbl->setStyleSheet("font-size: 11px; color: #d5d2e3;");
        legendBar->addWidget(swatch);
        legendBar->addWidget(lbl);
    };

    addLegendItem("#5a7468", "#7ea090", "Турнир");
    addLegendItem("#6f8360", "#95ad84", "Партия");
    addLegendItem("#47625d", "#6d8f88", "Тренировка");
    addLegendItem("#5a5848", "#838068", "Завершено / отменено");
    legendBar->addStretch();
    rootLayout->addLayout(legendBar);

    _calendarScroll = makeOwned<QScrollArea>(page);
    _calendarScroll->setWidgetResizable(true);
    _calendarScroll->setFrameShape(QFrame::NoFrame);
    _calendarScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    _calendarScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    rootLayout->addWidget(_calendarScroll, 1);

    connect(prevWeekBtn, &QPushButton::clicked, this, [this, jumpDateEdit]() {
        _calendarWeekStart = _calendarWeekStart.addDays(-7);
        const QSignalBlocker blocker(jumpDateEdit);
        jumpDateEdit->setDate(_calendarWeekStart);
        refreshCalendar();
    });
    connect(todayBtn, &QPushButton::clicked, this, [this, jumpDateEdit]() {
        const QDate today = QDate::currentDate();
        _calendarWeekStart = mondayOfWeek(today);
        const QSignalBlocker blocker(jumpDateEdit);
        jumpDateEdit->setDate(today);
        refreshCalendar();
    });
    connect(nextWeekBtn, &QPushButton::clicked, this, [this, jumpDateEdit]() {
        _calendarWeekStart = _calendarWeekStart.addDays(7);
        const QSignalBlocker blocker(jumpDateEdit);
        jumpDateEdit->setDate(_calendarWeekStart);
        refreshCalendar();
    });
    connect(jumpDateEdit, &QDateEdit::dateChanged, this, [this](const QDate &d) {
        _calendarWeekStart = mondayOfWeek(d);
        refreshCalendar();
    });
    connect(kindCombo, &QComboBox::currentIndexChanged, this, [this](int) {
        refreshCalendar();
    });
    connect(memberCombo, &QComboBox::currentIndexChanged, this, [this](int) {
        refreshCalendar();
    });

    return page;
}

void MainWindow::refreshCalendar()
{
    if (!_calendarScroll || !_club) {
        return;
    }

    auto *memberCombo = _calendarPage ? _calendarPage->findChild<QComboBox *>("calendarMemberCombo") : nullptr;
    auto *kindCombo = _calendarPage ? _calendarPage->findChild<QComboBox *>("calendarKindCombo") : nullptr;
    auto *weekTitleLabel = _calendarPage ? _calendarPage->findChild<QLabel *>("calendarWeekTitleLabel") : nullptr;

    if (memberCombo) {
        const int prevMember = memberCombo->currentData().toInt();
        const QSignalBlocker blocker(memberCombo);
        memberCombo->clear();
        memberCombo->addItem("Все участники", -1);
        for (const auto &m : _club->getPlayers()) {
            if (m && !m->isArchived()) {
                memberCombo->addItem(
                    QString("ID %1 · %2").arg(m->getId()).arg(QString::fromStdString(m->getFullName())),
                    m->getId());
            }
        }
        const int idx = memberCombo->findData(prevMember);
        memberCombo->setCurrentIndex(idx >= 0 ? idx : 0);
    }

    const QDate weekStart = mondayOfWeek(_calendarWeekStart.isValid() ? _calendarWeekStart : QDate::currentDate());
    const QDate weekEnd = weekStart.addDays(6);

    if (weekTitleLabel) {
        weekTitleLabel->setText(QString("%1 — %2")
                                  .arg(weekStart.toString("dd.MM.yyyy"), weekEnd.toString("dd.MM.yyyy")));
    }

    const int kindFilter = kindCombo ? kindCombo->currentData().toInt() : 0;
    const int memberFilterId = memberCombo ? memberCombo->currentData().toInt() : -1;

    QVector<CalEvent> events;

    for (const auto &match : _club->getMatches()) {
        if (!match || match->isArchived() || !match->getWhitePlayer() || !match->getBlackPlayer()) {
            continue;
        }
        std::time_t startEpoch = 0;
        QDate d;
        QTime st;
        if (!parseDateTimeString(match->getDate().toString(), startEpoch, d, st) || d < weekStart || d > weekEnd) {
            continue;
        }

        Tournament::TimeControl ctrl = Tournament::TimeControl::Rapid;
        const bool isTourneyMatch = (match->getTournamentId() > 0);
        if (isTourneyMatch) {
            if (auto t = _club->findTournamentById(match->getTournamentId())) {
                ctrl = t->getTimeControl();
            }
        } else if (standaloneMatchControls().contains(match->getId())) {
            ctrl = standaloneMatchControls().value(match->getId());
        }

        const int durMin = estimatedMatchDurationMin(ctrl);
        CalEvent ev;
        ev.kind = isTourneyMatch ? 1 : 2;
        ev.id = match->getId();
        ev.date = d;
        ev.startTime = st;
        ev.endTime = st.addSecs(durMin * 60);
        ev.title = isTourneyMatch
            ? QString("Турнир #%1 · Партия #%2").arg(match->getTournamentId()).arg(match->getId())
            : QString("Партия #%1").arg(match->getId());
        ev.subtitle = QString("%1 — %2")
            .arg(QString::fromStdString(match->getWhitePlayer()->getFullName()),
                 QString::fromStdString(match->getBlackPlayer()->getFullName()));
        ev.muted = match->getResult().isPlayed();
        ev.memberIds = {match->getWhitePlayer()->getId(), match->getBlackPlayer()->getId()};
        events.push_back(std::move(ev));
    }

    for (const auto &event : _club->getEvents()) {
        auto tr = std::dynamic_pointer_cast<TrainingSession>(event);
        if (!tr || tr->isArchived()) {
            continue;
        }
        std::time_t sEp = 0, eEp = 0;
        QDate d;
        QTime st, et;
        if (!parseTrainingSchedule(*tr, sEp, eEp, d, st, et) || d < weekStart || d > weekEnd) {
            continue;
        }

        CalEvent ev;
        ev.kind = 3;
        ev.id = tr->getId();
        ev.date = d;
        ev.startTime = st;
        ev.endTime = et;
        ev.title = QString::fromStdString(std::string(tr->getTitle()));
        ev.subtitle = tr->getCoach()
            ? QString("Тренер: %1").arg(QString::fromStdString(tr->getCoach()->getFullName()))
            : QString("Тренировка");
        ev.muted = isTrainingCancelled(tr->getId()) || isTrainingCompleted(tr->getId());

        if (tr->getCoach()) {
            ev.memberIds.push_back(tr->getCoach()->getId());
        }
        for (const auto &p : tr->getParticipants()) {
            if (p && !ev.memberIds.contains(p->getId())) {
                ev.memberIds.push_back(p->getId());
            }
        }
        events.push_back(std::move(ev));
    }

    auto *gridContainer = makeManaged<QWidget>();
    auto *grid = makeOwned<QGridLayout>(gridContainer);
    grid->setSpacing(3);
    grid->setContentsMargins(2, 2, 2, 2);

    const int startHour = 8;
    const int endHour = 21;
    const int numHours = endHour - startHour + 1;
    const int cellHeight = 32;

    for (int h = 0; h < numHours; ++h) {
        grid->setRowMinimumHeight(h + 1, cellHeight);
        grid->setRowStretch(h + 1, 1);
    }
    for (int c = 0; c < 7; ++c) {
        grid->setColumnStretch(c + 1, 1);
    }

    auto *corner = makeOwned<QLabel>(gridContainer, "Время");
    corner->setFixedWidth(52);
    corner->setAlignment(Qt::AlignCenter);
    corner->setStyleSheet("font-size: 11px; font-weight: 700; color: #b8b5c8; padding: 2px;");
    grid->addWidget(corner, 0, 0);

    const QStringList dayNames = {"Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Вс"};
    const QDate today = QDate::currentDate();

    for (int col = 0; col < 7; ++col) {
        const QDate dayDate = weekStart.addDays(col);
        const bool isToday = (dayDate == today);
        auto *dayHdr = makeOwned<QLabel>(gridContainer,
            QString("%1 %2").arg(dayNames[col], dayDate.toString("dd.MM")));
        dayHdr->setAlignment(Qt::AlignCenter);
        dayHdr->setMinimumWidth(110);
        dayHdr->setStyleSheet(isToday
            ? "background-color: #744f76; color: #ffffff; font-size: 11px; font-weight: 700; border-radius: 5px; padding: 3px;"
            : "background-color: #454858; color: #f2f1f7; font-size: 11px; font-weight: 600; border-radius: 5px; padding: 3px;");
        grid->addWidget(dayHdr, 0, col + 1);
    }

    constexpr int squareSize = 14;
    constexpr int squareSpacing = 3;

    auto makeEventChip = [this, squareSize](QWidget *slotCell, const CalEvent &ev) -> QPushButton * {
        auto *chip = makeOwned<QPushButton>(slotCell);
        chip->setFixedSize(squareSize, squareSize);
        chip->setCursor(Qt::PointingHandCursor);
        chip->setText(QString());

        const QString kindLabel = (ev.kind == 1)
            ? QString("Турнирная партия")
            : ((ev.kind == 2) ? QString("Партия вне турнира") : QString("Тренировка"));

        chip->setToolTip(QString(
            "<b>%1</b> (%2–%3)<br>"
            "<b>Тип:</b> %4<br>"
            "%5")
            .arg(ev.title, ev.startTime.toString("HH:mm"), ev.endTime.toString("HH:mm"), kindLabel, ev.subtitle));

        QString bg = "#6f8360";
        QString border = "#95ad84";
        if (ev.muted) {
            bg = "#5a5848";
            border = "#838068";
        } else if (ev.kind == 1) {
            bg = "#5a7468";
            border = "#7ea090";
        } else if (ev.kind == 3) {
            bg = "#47625d";
            border = "#6d8f88";
        }

        chip->setStyleSheet(QString(
            "QPushButton { background-color: %1; border: 1px solid %2; "
            "border-radius: 3px; padding: 0px; margin: 0px; min-height: 0px; }"
            "QPushButton:hover { border: 2px solid #eef1ea; }")
            .arg(bg, border));

        const int evKind = ev.kind;
        const int evId = ev.id;
        connect(chip, &QPushButton::clicked, this, [this, evKind, evId]() {
            if (evKind == 1 || evKind == 2) {
                if (auto m = _club->findMatchById(evId)) {
                    if (m->getTournamentId() > 0) {
                        openTournamentMatch(this, m->getTournamentId(), evId);
                    } else {
                        Tournament::TimeControl ctrl = standaloneMatchControls().value(evId, Tournament::TimeControl::Rapid);
                        GameDialog dlg(_club.get(), evId, ctrl, this);
                        dlg.exec();
                        autoPersist();
                        refreshAll();
                    }
                }
                return;
            }
            for (int i = 0; i < _tabs->count(); ++i) {
                if (_tabs->tabText(i) == "Тренировки") {
                    _tabs->setCurrentIndex(i);
                    break;
                }
            }
            showTrainingDetails();
        });
        return chip;
    };

    for (int h = startHour; h <= endHour; ++h) {
        const int rowIdx = h - startHour + 1;
        auto *timeLbl = makeOwned<QLabel>(gridContainer, QString("%1:00").arg(h, 2, 10, QChar('0')));
        timeLbl->setFixedWidth(52);
        timeLbl->setAlignment(Qt::AlignVCenter | Qt::AlignHCenter);
        timeLbl->setStyleSheet("font-size: 11px; color: #b8b5c8; font-weight: 600;");
        grid->addWidget(timeLbl, rowIdx, 0);

        for (int col = 0; col < 7; ++col) {
            const QDate dayDate = weekStart.addDays(col);
            auto *slotCell = makeOwned<QWidget>(gridContainer);
            slotCell->setMinimumSize(110, cellHeight);
            slotCell->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            slotCell->setStyleSheet(
                "QWidget#calSlotCell { background-color: #353846; border: 1px solid #484c5e; border-radius: 5px; }");
            slotCell->setObjectName("calSlotCell");

            auto *cellLayout = makeOwned<QHBoxLayout>(slotCell);
            cellLayout->setContentsMargins(5, 3, 5, 3);
            cellLayout->setSpacing(squareSpacing);
            cellLayout->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

            for (const auto &ev : events) {
                const bool matchesSlot = (ev.date == dayDate) && (ev.startTime.hour() == h)
                    && (kindFilter == 0 || ev.kind == kindFilter)
                    && (memberFilterId <= 0 || ev.memberIds.contains(memberFilterId));
                if (matchesSlot) {
                    cellLayout->addWidget(makeEventChip(slotCell, ev));
                }
            }

            cellLayout->addStretch();
            grid->addWidget(slotCell, rowIdx, col + 1);
        }
    }

    _calendarScroll->setWidget(gridContainer);
}

void MainWindow::buildUi()
{
    auto *fileMenu = menuBar()->addMenu("Файл");
    fileMenu->addAction("Отчёт", this, &MainWindow::makeReport);
    fileMenu->addSeparator();
    fileMenu->addAction("Выход", this, &QWidget::close);

    auto *adminMenu = menuBar()->addMenu("Админ");
    adminMenu->addAction("Архив", this, [this]() { openArchiveDialog(); });
    adminMenu->addAction("Открыть журнал (логи)", this, &MainWindow::viewLog);

    _tabs = makeOwned<QTabWidget>(this);
    setCentralWidget(_tabs);

    auto attachSideActions = [](QWidget *page, QTableView *view, const QVector<QPushButton *> &buttons) {
        auto *rootLayout = qobject_cast<QVBoxLayout *>(page->layout());
        if (!rootLayout || !view) {
            return;
        }

        rootLayout->removeWidget(view);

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

        rootLayout->addLayout(bodyLayout, 1);
    };

    {
        auto *page = buildTableTab(_playersTab,
            {"ID", "ФИО", "Классика", "Рапид", "Блиц", "В", "Н", "П"});
        configureFixedTableView(_playersTab.view, {65, 280, 105, 105, 105, 65, 65, 65});

        auto *add = makeOwned<QPushButton>(page, "Добавить");
        auto *remove = makeOwned<QPushButton>(page, "Удалить");
        attachSideActions(page, _playersTab.view, {add, remove});

        connect(add, &QPushButton::clicked, this, &MainWindow::addPlayer);
        connect(remove, &QPushButton::clicked, this, &MainWindow::deletePlayer);
        connect(_playersTab.view, &QTableView::doubleClicked, this,
                [this](const QModelIndex &) { showPlayerHistory(); });

        _tabs->addTab(page, "Игроки");
    }

    {
        auto *page = buildTableTab(_coachesTab,
            {"ID", "ФИО", "Классика", "Рапид", "Блиц", "Стаж", "Специализации"});
        configureFixedTableView(_coachesTab.view, {65, 250, 100, 100, 100, 80, 260});

        auto *add = makeOwned<QPushButton>(page, "Добавить");
        auto *remove = makeOwned<QPushButton>(page, "Удалить");
        attachSideActions(page, _coachesTab.view, {add, remove});

        connect(add, &QPushButton::clicked, this, &MainWindow::addCoach);
        connect(remove, &QPushButton::clicked, this, &MainWindow::deleteCoach);
        connect(_coachesTab.view, &QTableView::doubleClicked, this,
                [this](const QModelIndex &) { showCoachInfo(); });

        _tabs->addTab(page, "Тренеры");
    }

    {
        auto *page = buildTableTab(_tournamentsTab,
            {"ID", "Название", "Контроль", "Система", "Участники", "Нужно игроков", "Партии", "Статус"});
        configureFixedTableView(_tournamentsTab.view, {65, 260, 115, 200, 105, 115, 85, 135});

        auto *add = makeOwned<QPushButton>(page, "Добавить");
        auto *remove = makeOwned<QPushButton>(page, "Удалить");
        attachSideActions(page, _tournamentsTab.view, {add, remove});

        connect(add, &QPushButton::clicked, this, &MainWindow::addTournament);
        connect(remove, &QPushButton::clicked, this, &MainWindow::deleteTournament);
        connect(_tournamentsTab.view, &QTableView::doubleClicked, this,
                [this](const QModelIndex &) { showTournamentInfo(); });

        _tabs->addTab(page, "Турниры");
    }

    {
        auto *page = buildTableTab(_trainingsTab,
            {"ID", "Название", "Тема и время", "Тренер", "Длительность (мин)", "Участники", "Статус"});
        configureFixedTableView(_trainingsTab.view, {65, 220, 290, 220, 165, 105, 155});

        auto *add = makeOwned<QPushButton>(page, "Добавить");
        auto *finish = makeOwned<QPushButton>(page, "Завершить (+ELO)");
        auto *cancel = makeOwned<QPushButton>(page, "Отменить");
        auto *remove = makeOwned<QPushButton>(page, "Удалить");
        attachSideActions(page, _trainingsTab.view, {add, finish, cancel, remove});

        connect(add, &QPushButton::clicked, this, &MainWindow::addTraining);
        connect(finish, &QPushButton::clicked, this, &MainWindow::finishTraining);
        connect(cancel, &QPushButton::clicked, this, &MainWindow::cancelTraining);
        connect(remove, &QPushButton::clicked, this, &MainWindow::deleteTraining);
        connect(_trainingsTab.view, &QTableView::doubleClicked, this,
                [this](const QModelIndex &) { showTrainingDetails(); });

        _tabs->addTab(page, "Тренировки");
    }

    {
        auto *page = buildTableTab(_matchesTab,
            {"ID", "Белые", "Чёрные", "Дата", "Статус", "Турнир"}, true);
        configureFixedTableView(_matchesTab.view, {65, 210, 210, 175, 340, 90});

        auto *add = makeOwned<QPushButton>(page, "Добавить");
        auto *remove = makeOwned<QPushButton>(page, "Удалить");
        attachSideActions(page, _matchesTab.view, {add, remove});

        connect(add, &QPushButton::clicked, this, &MainWindow::addMatch);
        connect(remove, &QPushButton::clicked, this, &MainWindow::deleteMatch);
        connect(_matchesTab.view, &QTableView::doubleClicked, this,
                [this](const QModelIndex &) { playMatch(); });

        _tabs->addTab(page, "Матчи");
    }

    {
        _calendarPage = buildCalendarTab();
        _tabs->addTab(_calendarPage, "Календарь");
    }
}

QWidget *MainWindow::buildTableTab(Tab &tab, const QStringList &headers, bool withMatchStatusFilter)
{
    Q_UNUSED(headers);

    tab.model = makeOwned<ChessTableModel>(this);
    tab.proxy = makeOwned<QSortFilterProxyModel>(this);
    tab.proxy->setSourceModel(tab.model);
    tab.proxy->setSortRole(ChessTableModel::SortRole);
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
    tab.filter->setPlaceholderText("Фильтр по таблице...");

    auto *layout = makeOwned<QVBoxLayout>(page);
    layout->addWidget(tab.filter);

    if (withMatchStatusFilter) {
        auto *filterRow = makeManaged<QHBoxLayout>();
        filterRow->setSpacing(10);

        tab.statusFilter = makeOwned<QComboBox>(page);
        tab.statusFilter->addItem("Все матчи", 0);
        tab.statusFilter->addItem("Несыгранные", 1);
        tab.statusFilter->addItem("Сыгранные", 2);
        tab.statusFilter->setMinimumWidth(160);

        auto *tournamentFilter = makeOwned<QComboBox>(page);
        tournamentFilter->setObjectName("matchTournamentFilter");
        tournamentFilter->addItem("Все турниры и вне турнира", -999);
        tournamentFilter->addItem("Только вне турнира", 0);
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
        message(QString("Файл не найден:\n%1").arg(QDir::toNativeSeparators(path)));
        return;
    }

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "Ошибка чтения",
                             QString("Не удалось открыть файл:\n%1").arg(QDir::toNativeSeparators(path)));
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
    auto *refreshBtn = makeOwned<QPushButton>(&dialog, "Обновить");
    auto *closeBtn = makeOwned<QPushButton>(&dialog, "Закрыть");
    buttons->addWidget(refreshBtn);
    buttons->addStretch();
    buttons->addWidget(closeBtn);

    layout->addWidget(viewer, 1);
    layout->addLayout(buttons);

    connect(refreshBtn, &QPushButton::clicked, &dialog, [&dialog, viewer, path]() {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            viewer->setPlainText(QString::fromUtf8(f.readAll()));
            f.close();
        } else {
            QMessageBox::warning(&dialog, "Ошибка чтения", "Не удалось перечитать файл.");
        }
    });
    connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}

void MainWindow::openArchiveDialog()
{
    if (!_club) {
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle("Архив клуба");
    dialog.resize(860, 520);

    auto *layout = makeOwned<QVBoxLayout>(&dialog);
    auto *subTabs = makeOwned<QTabWidget>(&dialog);
    layout->addWidget(subTabs, 1);

    auto makeArchivePage = [subTabs](const QString &tabTitle, const QStringList &headers, bool withRestoreButton) {
        auto *page = makeOwned<QWidget>(subTabs);
        auto *pLayout = makeOwned<QVBoxLayout>(page);
        auto *table = makeOwned<QTableWidget>(page);
        table->setColumnCount(headers.size());
        table->setHorizontalHeaderLabels(headers);
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setSelectionMode(QAbstractItemView::SingleSelection);
        table->verticalHeader()->setVisible(false);
        pLayout->addWidget(table, 1);

        QPushButton *restoreBtn = nullptr;
        if (withRestoreButton) {
            auto *btnRow = makeManaged<QHBoxLayout>();
            restoreBtn = makeOwned<QPushButton>(page, "Восстановить из архива");
            btnRow->addWidget(restoreBtn);
            btnRow->addStretch();
            pLayout->addLayout(btnRow);
        }

        subTabs->addTab(page, tabTitle);
        return std::make_pair(table, restoreBtn);
    };

    auto [membersTable, restoreMemberBtn] = makeArchivePage("Участники", {"ID", "Роль", "ФИО", "Рейтинг"}, true);
    auto [eventsTable, restoreEventBtn] = makeArchivePage("События", {"ID", "Тип", "Название"}, true);
    auto [matchesTable, restoreMatchBtn] = makeArchivePage("Матчи", {"ID", "Белые", "Чёрные", "Дата", "Результат"}, false);
    Q_UNUSED(restoreMatchBtn);

    auto reloadArchive = [this, membersTable, eventsTable, matchesTable]() {
        QVector<std::shared_ptr<Member>> archMembers;
        for (const auto &m : _club->getPlayers()) {
            if (m && m->isArchived()) {
                archMembers.push_back(m);
            }
        }
        membersTable->setRowCount(archMembers.size());
        for (int i = 0; i < archMembers.size(); ++i) {
            const auto &m = archMembers[i];
            auto *idItem = makeTableItem(QString::number(m->getId()));
            idItem->setData(Qt::UserRole, m->getId());
            membersTable->setItem(i, 0, idItem);
            membersTable->setItem(i, 1, makeTableItem(QString::fromStdString(m->getRole())));
            membersTable->setItem(i, 2, makeTableItem(QString::fromStdString(m->getFullName())));
            membersTable->setItem(i, 3, makeTableItem(QString::number(m->getRatings().getClassical())));
        }
        configureFixedTableWidget(membersTable, {70, 120, 320, 140});

        QVector<std::shared_ptr<Event>> archEvents;
        for (const auto &e : _club->getEvents()) {
            if (e && e->isArchived()) {
                archEvents.push_back(e);
            }
        }
        eventsTable->setRowCount(archEvents.size());
        for (int i = 0; i < archEvents.size(); ++i) {
            const auto &e = archEvents[i];
            auto *idItem = makeTableItem(QString::number(e->getId()));
            idItem->setData(Qt::UserRole, e->getId());
            eventsTable->setItem(i, 0, idItem);
            eventsTable->setItem(i, 1, makeTableItem(QString::fromStdString(e->getType())));
            eventsTable->setItem(i, 2, makeTableItem(QString::fromStdString(std::string(e->getTitle()))));
        }
        configureFixedTableWidget(eventsTable, {70, 150, 430});

        QVector<std::shared_ptr<Match>> archMatches;
        for (const auto &m : _club->getMatches()) {
            if (m && m->isArchived()) {
                archMatches.push_back(m);
            }
        }
        matchesTable->setRowCount(archMatches.size());
        for (int i = 0; i < archMatches.size(); ++i) {
            const auto &m = archMatches[i];
            auto *idItem = makeTableItem(QString::number(m->getId()));
            idItem->setData(Qt::UserRole, m->getId());
            matchesTable->setItem(i, 0, idItem);
            matchesTable->setItem(i, 1, makeTableItem(QString::fromStdString(m->getWhitePlayer()->getFullName())));
            matchesTable->setItem(i, 2, makeTableItem(QString::fromStdString(m->getBlackPlayer()->getFullName())));
            matchesTable->setItem(i, 3, makeTableItem(QString::fromStdString(m->getDate().toString())));
            matchesTable->setItem(i, 4, makeTableItem(matchResultLabel(*m)));
        }
        configureFixedTableWidget(matchesTable, {65, 190, 190, 165, 210});
    };

    reloadArchive();

    connect(restoreMemberBtn, &QPushButton::clicked, &dialog, [this, membersTable, reloadArchive]() {
        const int row = membersTable->currentRow();
        if (row < 0 || !membersTable->item(row, 0)) return;
        const int id = membersTable->item(row, 0)->data(Qt::UserRole).toInt();
        if (_club->unarchivePlayer(id)) {
            logAction(QString("восстановлен из архива участник ID=%1").arg(id));
            autoPersist();
            refreshAll();
            reloadArchive();
        }
    });

    connect(restoreEventBtn, &QPushButton::clicked, &dialog, [this, eventsTable, reloadArchive]() {
        const int row = eventsTable->currentRow();
        if (row < 0 || !eventsTable->item(row, 0)) return;
        const int id = eventsTable->item(row, 0)->data(Qt::UserRole).toInt();
        if (_club->unarchiveEvent(id)) {
            logAction(QString("восстановлено из архива событие ID=%1").arg(id));
            autoPersist();
            refreshAll();
            reloadArchive();
        }
    });

    connect(membersTable, &QTableWidget::cellDoubleClicked, &dialog, [this, &dialog, membersTable](int row, int) {
        if (row < 0 || !membersTable->item(row, 0)) return;
        const int id = membersTable->item(row, 0)->data(Qt::UserRole).toInt();
        if (auto member = _club->findPlayerById(id)) {
            QMessageBox::information(&dialog, "Информация об участнике",
                QString("Роль: %1\nФИО: %2\nID: %3\nРейтинг (классика/рапид/блиц): %4 / %5 / %6\nВ/Н/П: %7 / %8 / %9")
                    .arg(QString::fromStdString(member->getRole()))
                    .arg(QString::fromStdString(member->getFullName()))
                    .arg(member->getId())
                    .arg(member->getRatings().getClassical())
                    .arg(member->getRatings().getRapid())
                    .arg(member->getRatings().getBlitz())
                    .arg(member->getWins())
                    .arg(member->getDraws())
                    .arg(member->getLosses()));
        }
    });

    connect(eventsTable, &QTableWidget::cellDoubleClicked, &dialog, [this, &dialog, eventsTable](int row, int) {
        if (row < 0 || !eventsTable->item(row, 0)) return;
        const int id = eventsTable->item(row, 0)->data(Qt::UserRole).toInt();
        if (auto ev = _club->findEventById(id)) {
            QMessageBox::information(&dialog, "Информация о событии",
                QString("Тип: %1\nНазвание: %2\nID: %3")
                    .arg(QString::fromStdString(ev->getType()))
                    .arg(QString::fromStdString(std::string(ev->getTitle())))
                    .arg(ev->getId()));
        }
    });

    connect(matchesTable, &QTableWidget::cellDoubleClicked, &dialog, [this, &dialog, matchesTable](int row, int) {
        if (row < 0 || !matchesTable->item(row, 0)) return;
        const int id = matchesTable->item(row, 0)->data(Qt::UserRole).toInt();
        auto match = _club->findMatchById(id);
        if (!match) return;

        if (match->hasGame() && match->game()) {
            Tournament::TimeControl control = Tournament::TimeControl::Rapid;
            if (match->getTournamentId() > 0) {
                if (auto tournament = _club->findTournamentById(match->getTournamentId())) {
                    control = tournament->getTimeControl();
                }
            } else if (standaloneMatchControls().contains(id)) {
                control = standaloneMatchControls().value(id);
            }
            GameDialog gameDlg(_club.get(), id, control, &dialog);
            gameDlg.exec();
        } else {
            QMessageBox::information(&dialog, "Информация о матче",
                QString("Партия #%1\nБелые: %2\nЧёрные: %3\nДата: %4\nРезультат: %5")
                    .arg(match->getId())
                    .arg(QString::fromStdString(match->getWhitePlayer()->getFullName()))
                    .arg(QString::fromStdString(match->getBlackPlayer()->getFullName()))
                    .arg(QString::fromStdString(match->getDate().toString()))
                    .arg(matchResultLabel(*match)));
        }
    });

    auto *closeRow = makeManaged<QHBoxLayout>();
    auto *closeBtn = makeOwned<QPushButton>(&dialog, "Закрыть");
    closeRow->addStretch();
    closeRow->addWidget(closeBtn);
    layout->addLayout(closeRow);
    connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}

void MainWindow::openTournamentMatch(QWidget *parent, int tournamentId, int matchId)
{
    auto tournament = _club ? _club->findTournamentById(tournamentId) : nullptr;
    auto match = _club ? _club->findMatchById(matchId) : nullptr;
    if (!tournament || !match) {
        QMessageBox::information(parent, "Партия", "Партия не найдена.");
        return;
    }
    if (match->getWhitePlayer() && match->getBlackPlayer()
        && match->getWhitePlayer()->getId() == match->getBlackPlayer()->getId()) {
        QMessageBox::warning(parent, "Партия", "Некорректная партия: игрок не может играть сам с собой.");
        return;
    }
    if (!match->hasGame()) {
        QMessageBox::information(parent, "Партия",
                                 "У этой партии нет истории ходов (она импортирована из старого формата).");
        return;
    }

    GameDialog gameDlg(_club.get(), matchId, tournament->getTimeControl(), parent);
    gameDlg.exec();
    ensureMatchHasReason(match);

    if (isTournamentCompleted(tournament) && !eloAppliedTournaments().contains(tournamentId)) {
        applyTournamentEloIfCompleted(tournament);
        logAction(QString("начислен/списан ELO за завершение турнира ID=%1").arg(tournamentId));
    }

    autoPersist();
    refreshAll();
}

void MainWindow::refreshAll()
{
    refreshPlayers();
    refreshCoaches();
    refreshTournaments();
    refreshTrainings();
    refreshMatches();
    refreshCalendar();
}

void MainWindow::refreshPlayers()
{
    QVector<ChessTableModel::Row> rows;

    for (const auto &member : _club->getPlayers()) {
        auto player = std::dynamic_pointer_cast<Player>(member);
        if (!player || player->isArchived()) {
            continue;
        }

        ChessTableModel::Row row;
        row.id = player->getId();
        row.muted = false;
        row.text = {
            QString::number(player->getId()),
            QString::fromStdString(player->getFullName()),
            QString::number(player->getRatings().getClassical()),
            QString::number(player->getRatings().getRapid()),
            QString::number(player->getRatings().getBlitz()),
            QString::number(player->getWins()),
            QString::number(player->getDraws()),
            QString::number(player->getLosses())
        };
        row.values = {
            player->getId(),
            QString::fromStdString(player->getFullName()),
            player->getRatings().getClassical(),
            player->getRatings().getRapid(),
            player->getRatings().getBlitz(),
            player->getWins(),
            player->getDraws(),
            player->getLosses()
        };
        rows.push_back(row);
    }

    _playersTab.model->resetRows(
        {"ID", "ФИО", "Классика", "Рапид", "Блиц", "В", "Н", "П"}, rows);
    configureFixedTableView(_playersTab.view, {65, 280, 105, 105, 105, 65, 65, 65});
}

void MainWindow::refreshCoaches()
{
    QVector<ChessTableModel::Row> rows;

    for (const auto &member : _club->getPlayers()) {
        auto coach = std::dynamic_pointer_cast<Coach>(member);
        if (!coach || coach->isArchived()) {
            continue;
        }

        const QString specs = QString::fromStdString(coach->specializationsToString());

        ChessTableModel::Row row;
        row.id = coach->getId();
        row.muted = false;
        row.text = {
            QString::number(coach->getId()),
            QString::fromStdString(coach->getFullName()),
            QString::number(coach->getRatings().getClassical()),
            QString::number(coach->getRatings().getRapid()),
            QString::number(coach->getRatings().getBlitz()),
            QString::number(coach->getExperienceYears()),
            specs
        };
        row.values = {
            coach->getId(),
            QString::fromStdString(coach->getFullName()),
            coach->getRatings().getClassical(),
            coach->getRatings().getRapid(),
            coach->getRatings().getBlitz(),
            coach->getExperienceYears(),
            specs
        };
        rows.push_back(row);
    }

    _coachesTab.model->resetRows(
        {"ID", "ФИО", "Классика", "Рапид", "Блиц", "Стаж", "Специализации"}, rows);
    configureFixedTableView(_coachesTab.view, {65, 250, 100, 100, 100, 80, 260});
}

void MainWindow::refreshTournaments()
{
    QVector<ChessTableModel::Row> rows;

    for (const auto &event : _club->getEvents()) {
        auto tournament = std::dynamic_pointer_cast<Tournament>(event);
        if (!tournament || tournament->isArchived()) {
            continue;
        }

        const int tid = tournament->getId();
        const QString statusStr = tournamentStatusLabel(tid);

        ChessTableModel::Row row;
        row.id = tid;
        row.muted = isTournamentFinished(tid) || isTournamentCompleted(tournament);
        row.text = {
            QString::number(tid),
            QString::fromStdString(std::string(tournament->getTitle())),
            timeControlName(tournament->getTimeControl()),
            QString::fromStdString(tournament->getSystem()->getName()),
            QString::number(tournament->getParticipants().size()),
            QString::number(tournament->getMaxPlayers()),
            QString::number(tournament->getMatches().size()),
            statusStr
        };
        row.values = {
            tid,
            QString::fromStdString(std::string(tournament->getTitle())),
            timeControlName(tournament->getTimeControl()),
            QString::fromStdString(tournament->getSystem()->getName()),
            static_cast<int>(tournament->getParticipants().size()),
            tournament->getMaxPlayers(),
            static_cast<int>(tournament->getMatches().size()),
            statusStr
        };
        rows.push_back(row);
    }

    _tournamentsTab.model->resetRows(
        {"ID", "Название", "Контроль", "Система", "Участники", "Нужно игроков", "Партии", "Статус"}, rows);
    configureFixedTableView(_tournamentsTab.view, {65, 260, 115, 200, 105, 115, 85, 135});
}

void MainWindow::refreshTrainings()
{
    QVector<ChessTableModel::Row> rows;

    for (const auto &event : _club->getEvents()) {
        auto training = std::dynamic_pointer_cast<TrainingSession>(event);
        if (!training || training->isArchived()) {
            continue;
        }

        const QString coachName = training->getCoach()
            ? QString::fromStdString(training->getCoach()->getFullName())
            : QString("—");
        const QString statusStr = trainingStatusLabel(training->getId());

        ChessTableModel::Row row;
        row.id = training->getId();
        row.muted = isTrainingCancelled(training->getId());
        row.text = {
            QString::number(training->getId()),
            QString::fromStdString(std::string(training->getTitle())),
            QString::fromStdString(std::string(training->getTopic())),
            coachName,
            QString::number(training->getDurationMinutes()),
            QString::number(training->getParticipants().size()),
            statusStr
        };
        row.values = {
            training->getId(),
            QString::fromStdString(std::string(training->getTitle())),
            QString::fromStdString(std::string(training->getTopic())),
            coachName,
            training->getDurationMinutes(),
            static_cast<int>(training->getParticipants().size()),
            statusStr
        };
        rows.push_back(row);
    }

    _trainingsTab.model->resetRows(
        {"ID", "Название", "Тема и время", "Тренер", "Длительность (мин)", "Участники", "Статус"}, rows);
    configureFixedTableView(_trainingsTab.view, {65, 220, 290, 220, 165, 105, 155});
}

void MainWindow::refreshMatches()
{
    auto *tournamentFilter = _matchesTab.view
        ? _matchesTab.view->parentWidget()->findChild<QComboBox *>("matchTournamentFilter")
        : nullptr;

    if (tournamentFilter) {
        const int prevVal = tournamentFilter->currentData().toInt();
        const QSignalBlocker blocker(tournamentFilter);
        tournamentFilter->clear();
        tournamentFilter->addItem("Все матчи", -999);
        tournamentFilter->addItem("Вне турнира", 0);
        for (const auto &event : _club->getEvents()) {
            auto tournament = std::dynamic_pointer_cast<Tournament>(event);
            if (tournament && !tournament->isArchived()) {
                tournamentFilter->addItem(
                    QString("Турнир #%1 · %2")
                        .arg(tournament->getId())
                        .arg(QString::fromStdString(std::string(tournament->getTitle()))),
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
        if (tournamentFilterId == 0 && tid > 0) {
            continue;
        }
        if (tournamentFilterId > 0 && tid != tournamentFilterId) {
            continue;
        }

        const bool played = match->getResult().isPlayed();
        if (filterMode == 1 && played) {
            continue;
        }
        if (filterMode == 2 && !played) {
            continue;
        }

        const QString statusStr = matchStatusLabel(*match);
        const QString tournamentStr = tid > 0 ? QString::number(tid) : QString("—");

        ChessTableModel::Row row;
        row.id = match->getId();
        row.text = {
            QString::number(match->getId()),
            QString::fromStdString(match->getWhitePlayer()->getFullName()),
            QString::fromStdString(match->getBlackPlayer()->getFullName()),
            QString::fromStdString(match->getDate().toString()),
            statusStr,
            tournamentStr
        };
        row.values = {
            match->getId(),
            QString::fromStdString(match->getWhitePlayer()->getFullName()),
            QString::fromStdString(match->getBlackPlayer()->getFullName()),
            QString::fromStdString(match->getDate().toString()),
            statusStr,
            tid
        };
        rows.push_back(row);
    }

    _matchesTab.model->resetRows(
        {"ID", "Белые", "Чёрные", "Дата", "Статус", "Турнир"}, rows);
    configureFixedTableView(_matchesTab.view, {65, 210, 210, 175, 340, 90});
}

int MainWindow::selectedId(const Tab &tab) const
{
    if (!tab.view->selectionModel()) {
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
    try {
        StorageManager::logAction(filePath(LOG_FILE).toStdString(), action.toStdString());
    } catch (const ChessException &) {
    }
}

void MainWindow::message(const QString &text)
{
    QMessageBox::information(this, "chessClub", text);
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
            id, dialog.firstName.toStdString(), dialog.lastName.toStdString(),
            dialog.middleName.toStdString(),
            Ratings(dialog.classical, dialog.rapid, dialog.blitz), 0, 0, 0));

        logAction(QString("добавлен игрок ID=%1").arg(id));
        autoPersist();
        refreshAll();
        statusBar()->showMessage(QString("Игрок добавлен, ID %1").arg(id), 4000);
    } catch (const ChessException &e) {
        QMessageBox::warning(this, "Ошибка", e.what());
    }
}

void MainWindow::showPlayerHistory()
{
    const int id = selectedId(_playersTab);
    if (id < 0) {
        message("Выберите игрока в таблице.");
        return;
    }

    auto player = std::dynamic_pointer_cast<Player>(_club->findPlayerById(id));
    if (!player) {
        message("Это не игрок.");
        return;
    }

    const auto matches = _club->matchesOfPlayer(id);

    QDialog dialog(this);
    dialog.setWindowTitle(QString("Игрок: %1")
                              .arg(QString::fromStdString(player->getFullName())));
    dialog.resize(860, 520);

    auto *mainLayout = makeOwned<QVBoxLayout>(&dialog);
    auto *summaryLabel = makeOwned<QLabel>(&dialog);
    summaryLabel->setText(
        QString("<b>%1</b> (ID %2) · Рейтинги: классика %3 / рапид %4 / блиц %5 · В/Н/П: <b>%6 / %7 / %8</b> · Партий: %9")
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
    matchesTable->setColumnCount(5);
    matchesTable->setHorizontalHeaderLabels({"Дата", "Цвет", "Соперник", "Результат и причина", "Турнир"});
    matchesTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    matchesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    matchesTable->setSelectionMode(QAbstractItemView::SingleSelection);
    matchesTable->verticalHeader()->setVisible(false);

    matchesTable->setRowCount(static_cast<int>(matches.size()));
    for (int i = 0; i < static_cast<int>(matches.size()); ++i) {
        const auto &match = matches[static_cast<size_t>(i)];
        const bool isWhite = match->getWhitePlayer()->getId() == id;
        auto opponent = isWhite ? match->getBlackPlayer() : match->getWhitePlayer();
        const auto result = match->getResult();

        QString outcome = "не сыграна";
        if (result.isPlayed()) {
            const double score = isWhite ? result.getWhiteScore() : result.getBlackScore();
            if (score >= 1.0) outcome = "победа";
            else if (score > 0.0) outcome = "ничья";
            else outcome = "поражение";

            QString reasonStr = QString::fromStdString(result.reasonToString()).trimmed();
            if (reasonStr.isEmpty()) {
                reasonStr = "мат / по правилам игры";
            }
            outcome += QString(" · причина: %1").arg(reasonStr);
        }

        QString tournamentLabel = "—";
        if (match->getTournamentId() > 0) {
            if (auto tournament = _club->findTournamentById(match->getTournamentId())) {
                tournamentLabel = QString::fromStdString(std::string(tournament->getTitle()));
            } else {
                tournamentLabel = QString("Турнир #%1").arg(match->getTournamentId());
            }
        }

        matchesTable->setItem(i, 0, makeTableItem(QString::fromStdString(match->getDate().toString())));
        matchesTable->setItem(i, 1, makeTableItem(isWhite ? "белые" : "чёрные"));
        matchesTable->setItem(i, 2, makeTableItem(QString::fromStdString(opponent->getFullName())));
        matchesTable->setItem(i, 3, makeTableItem(outcome));
        matchesTable->setItem(i, 4, makeTableItem(tournamentLabel));
    }

    configureFixedTableWidget(matchesTable, {155, 85, 200, 250, 140});

    historyLayout->addWidget(matchesTable, 1);
    subTabs->addTab(historyPage, "История матчей");

    auto *profilePage = makeOwned<QWidget>(subTabs);
    auto *profileLayout = makeOwned<QVBoxLayout>(profilePage);
    auto *profileView = makeOwned<QTextEdit>(profilePage);
    profileView->setReadOnly(true);
    profileView->setPlainText(
        QString("ФИО: %1\n"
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
    subTabs->addTab(profilePage, "Профиль");

    auto *closeRow = makeManaged<QHBoxLayout>();
    auto *closeBtn = makeOwned<QPushButton>(&dialog, "Закрыть");
    closeRow->addStretch();
    closeRow->addWidget(closeBtn);
    mainLayout->addLayout(closeRow);
    connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}

void MainWindow::showCoachInfo()
{
    const int id = selectedId(_coachesTab);
    if (id < 0) {
        message("Выберите тренера в таблице.");
        return;
    }

    auto coach = std::dynamic_pointer_cast<Coach>(_club->findPlayerById(id));
    if (!coach) {
        message("Тренер не найден.");
        return;
    }

    QVector<std::shared_ptr<TrainingSession>> coachTrainings;
    for (const auto &event : _club->getEvents()) {
        auto tr = std::dynamic_pointer_cast<TrainingSession>(event);
        if (tr && tr->getCoach() && tr->getCoach()->getId() == id) {
            coachTrainings.push_back(tr);
        }
    }

    const QString specs = QString::fromStdString(coach->specializationsToString());

    QDialog dialog(this);
    dialog.setWindowTitle(QString("Тренер: %1")
                              .arg(QString::fromStdString(coach->getFullName())));
    dialog.resize(860, 520);

    auto *mainLayout = makeOwned<QVBoxLayout>(&dialog);
    auto *summaryLabel = makeOwned<QLabel>(&dialog);
    summaryLabel->setText(
        QString("<b>%1</b> (ID %2) · Стаж: <b>%3 лет</b> · Специализации: <b>%4</b> · Тренировок: %5")
            .arg(QString::fromStdString(coach->getFullName()))
            .arg(id)
            .arg(coach->getExperienceYears())
            .arg(specs)
            .arg(coachTrainings.size()));
    mainLayout->addWidget(summaryLabel);

    auto *subTabs = makeOwned<QTabWidget>(&dialog);
    mainLayout->addWidget(subTabs, 1);

    auto *trainingsPage = makeOwned<QWidget>(subTabs);
    auto *trainingsLayout = makeOwned<QVBoxLayout>(trainingsPage);
    auto *trainingsTable = makeOwned<QTableWidget>(trainingsPage);
    trainingsTable->setColumnCount(5);
    trainingsTable->setHorizontalHeaderLabels({"ID", "Название", "Тема и время", "Длительность", "Статус"});
    trainingsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    trainingsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    trainingsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    trainingsTable->verticalHeader()->setVisible(false);

    trainingsTable->setRowCount(coachTrainings.size());
    for (int i = 0; i < coachTrainings.size(); ++i) {
        const auto &tr = coachTrainings[i];
        trainingsTable->setItem(i, 0, makeTableItem(QString::number(tr->getId())));
        trainingsTable->setItem(i, 1, makeTableItem(QString::fromStdString(std::string(tr->getTitle()))));
        trainingsTable->setItem(i, 2, makeTableItem(QString::fromStdString(std::string(tr->getTopic()))));
        trainingsTable->setItem(i, 3, makeTableItem(QString("%1 мин").arg(tr->getDurationMinutes())));
        trainingsTable->setItem(i, 4, makeTableItem(trainingStatusLabel(tr->getId())));
    }

    configureFixedTableWidget(trainingsTable, {60, 190, 290, 115, 150});

    trainingsLayout->addWidget(trainingsTable, 1);
    subTabs->addTab(trainingsPage, "Тренировки");

    auto *profilePage = makeOwned<QWidget>(subTabs);
    auto *profileLayout = makeOwned<QVBoxLayout>(profilePage);
    auto *profileView = makeOwned<QTextEdit>(profilePage);
    profileView->setReadOnly(true);
    profileView->setPlainText(
        QString("ФИО: %1\n"
                "ID: %2\n"
                "Стаж: %3 лет\n"
                "Специализации: %4\n"
                "Рейтинги (классика / рапид / блиц): %5 / %6 / %7\n"
                "Проведено / запланировано тренировок: %8")
            .arg(QString::fromStdString(coach->getFullName()))
            .arg(id)
            .arg(coach->getExperienceYears())
            .arg(specs)
            .arg(coach->getRatings().getClassical())
            .arg(coach->getRatings().getRapid())
            .arg(coach->getRatings().getBlitz())
            .arg(coachTrainings.size()));
    profileLayout->addWidget(profileView, 1);
    subTabs->addTab(profilePage, "Профиль");

    auto *closeRow = makeManaged<QHBoxLayout>();
    auto *closeBtn = makeOwned<QPushButton>(&dialog, "Закрыть");
    closeRow->addStretch();
    closeRow->addWidget(closeBtn);
    mainLayout->addLayout(closeRow);
    connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}

void MainWindow::deletePlayer()
{
    const int id = selectedId(_playersTab);
    if (id < 0) {
        message("Выберите игрока в таблице.");
        return;
    }

    if (QMessageBox::question(this, "Удаление",
                              QString("Удалить участника ID %1? При наличии истории он будет перемещён в архив.").arg(id))
        != QMessageBox::Yes) {
        return;
    }

    auto member = _club->findPlayerById(id);
    if (_club->removePlayer(id)) {
        const bool movedToArchive = member && member->isArchived();
        logAction(movedToArchive
            ? QString("участник ID=%1 перемещён в архив").arg(id)
            : QString("удалён участник ID=%1").arg(id));
        autoPersist();
        refreshAll();
        statusBar()->showMessage(movedToArchive ? "Перемещено в архив." : "Удалено.", 4000);
    } else {
        message("Участник не найден.");
    }
}

void MainWindow::addCoach()
{
    AddCoachDialog dialog(this);
    prepareSpinAndEditWidgets(&dialog);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    std::vector<Coach::Discipline> specs;
    for (int code : dialog.specializations) {
        if (code == 0) specs.push_back(Coach::Discipline::Classical);
        else if (code == 1) specs.push_back(Coach::Discipline::Rapid);
        else if (code == 2) specs.push_back(Coach::Discipline::Blitz);
    }

    try {
        const int id = _club->nextPlayerId();
        _club->addPlayer(std::make_shared<Coach>(
            id, dialog.firstName.toStdString(), dialog.lastName.toStdString(),
            dialog.middleName.toStdString(),
            Ratings(dialog.classical, dialog.rapid, dialog.blitz), 0, 0, 0,
            dialog.experience, specs));

        logAction(QString("добавлен тренер ID=%1").arg(id));
        autoPersist();
        refreshAll();
        statusBar()->showMessage(QString("Тренер добавлен, ID %1").arg(id), 4000);
    } catch (const ChessException &e) {
        QMessageBox::warning(this, "Ошибка", e.what());
    }
}

void MainWindow::deleteCoach()
{
    const int id = selectedId(_coachesTab);
    if (id < 0) {
        message("Выберите тренера в таблице.");
        return;
    }

    if (QMessageBox::question(this, "Удаление", QString("Удалить тренера ID %1?").arg(id))
        != QMessageBox::Yes) {
        return;
    }

    auto member = _club->findPlayerById(id);
    if (_club->removePlayer(id)) {
        const bool movedToArchive = member && member->isArchived();
        logAction(movedToArchive
            ? QString("тренер ID=%1 перемещён в архив").arg(id)
            : QString("удалён тренер ID=%1").arg(id));
        autoPersist();
        refreshAll();
        statusBar()->showMessage(movedToArchive ? "Перемещено в архив." : "Удалено.", 4000);
    } else {
        message("Тренер не найден.");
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
    if (dialog.system == 0) {
        system = std::make_shared<RoundRobinSystem>(1, true);
    } else if (dialog.system == 1) {
        system = std::make_shared<SwissSystem>(5, true);
    } else {
        system = std::make_shared<KnockoutSystem>(false);
    }

    try {
        const int id = _club->nextEventId();
        _club->addEvent(std::make_shared<Tournament>(
            id, dialog.title.toStdString(),
            static_cast<Tournament::TimeControl>(dialog.timeControl),
            system, dialog.maxPlayers));

        logAction(QString("добавлен турнир ID=%1, нужно игроков=%2").arg(id).arg(dialog.maxPlayers));
        autoPersist();
        refreshAll();
        statusBar()->showMessage(
            QString("Турнир добавлен, ID %1 (обязательно игроков: %2)").arg(id).arg(dialog.maxPlayers), 4000);
    } catch (const ChessException &e) {
        QMessageBox::warning(this, "Ошибка", e.what());
    }
}

void MainWindow::finishTournament()
{
    const int tournamentId = selectedId(_tournamentsTab);
    if (tournamentId < 0) {
        message("Выберите турнир в таблице.");
        return;
    }

    auto tournament = _club->findTournamentById(tournamentId);
    if (!tournament) {
        message("Турнир не найден.");
        return;
    }

    if (_finishedTournaments.contains(tournamentId)) {
        message("Состав турнира уже сформирован и зафиксирован.");
        return;
    }

    int enrolledCount = 0;
    for (const auto &member : tournament->getParticipants()) {
        if (member) {
            ++enrolledCount;
        }
    }

    const int requiredCount = tournament->getMaxPlayers();
    if (enrolledCount != requiredCount) {
        QMessageBox::warning(this, "Неполный состав",
                             QString("Для формирования турнира нужно ровно %1 игроков (сейчас записано %2).")
                                 .arg(requiredCount)
                                 .arg(enrolledCount));
        return;
    }

    if (QMessageBox::question(
            this,
            "Сформировать турнир",
            QString("Сформировать турнир «%1» (ID %2) с составом участников (%3/%3)?\n"
                    "После формирования изменять состав участников нельзя.")
                .arg(QString::fromStdString(std::string(tournament->getTitle())))
                .arg(tournamentId)
                .arg(requiredCount))
        != QMessageBox::Yes) {
        return;
    }

    _finishedTournaments.insert(tournamentId);
    logAction(QString("сформирован состав турнира ID=%1").arg(tournamentId));
    autoPersist();
    refreshAll();
    statusBar()->showMessage(QString("Турнир ID %1 сформирован.").arg(tournamentId), 4000);
}

void MainWindow::deleteTournament()
{
    const int id = selectedId(_tournamentsTab);
    if (id < 0) {
        message("Выберите турнир в таблице.");
        return;
    }

    if (QMessageBox::question(this, "Удаление",
                              QString("Удалить турнир ID %1? Если в нём есть партии, он будет перемещён в архив.").arg(id))
        != QMessageBox::Yes) {
        return;
    }

    auto event = _club->findEventById(id);
    if (_club->removeEvent(id)) {
        const bool movedToArchive = event && event->isArchived();
        if (!movedToArchive) {
            _finishedTournaments.remove(id);
            eloAppliedTournaments().remove(id);
        }
        logAction(movedToArchive
            ? QString("турнир ID=%1 перемещён в архив").arg(id)
            : QString("удалён турнир ID=%1").arg(id));
        autoPersist();
        refreshAll();
        statusBar()->showMessage(movedToArchive ? "Турнир перемещён в архив." : "Удалено.", 4000);
    } else {
        message("Турнир не найден.");
    }
}

void MainWindow::enrollPlayer()
{
    const int tournamentId = selectedId(_tournamentsTab);
    if (tournamentId < 0) {
        message("Выберите турнир в таблице.");
        return;
    }

    if (isTournamentFinished(tournamentId)) {
        message("Состав турнира уже сформирован — изменять участников нельзя.");
        return;
    }

    auto tournament = _club->findTournamentById(tournamentId);
    if (!tournament || tournament->isArchived()) {
        message("Турнир не найден или в архиве.");
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle("Состав участников турнира");
    dialog.resize(480, 390);

    auto *layout = makeOwned<QVBoxLayout>(&dialog);
    auto *headerLabel = makeOwned<QLabel>(&dialog);
    layout->addWidget(headerLabel);

    auto *currentList = makeOwned<QListWidget>(&dialog);
    layout->addWidget(makeOwned<QLabel>(&dialog, "Записанные участники:"));
    layout->addWidget(currentList, 1);

    auto *withdrawBtn = makeOwned<QPushButton>(&dialog, "Снять выбранного");
    auto *withdrawRow = makeManaged<QHBoxLayout>();
    withdrawRow->addStretch();
    withdrawRow->addWidget(withdrawBtn);
    layout->addLayout(withdrawRow);

    auto *combo = makeOwned<QComboBox>(&dialog);
    layout->addWidget(makeOwned<QLabel>(&dialog, "Добавить игрока в состав:"));

    auto *addRow = makeManaged<QHBoxLayout>();
    auto *enrollBtn = makeOwned<QPushButton>(&dialog, "Записать");
    addRow->addWidget(combo, 1);
    addRow->addWidget(enrollBtn);
    layout->addLayout(addRow);

    auto *closeBtn = makeOwned<QPushButton>(&dialog, "Закрыть");
    auto *bottomRow = makeManaged<QHBoxLayout>();
    bottomRow->addStretch();
    bottomRow->addWidget(closeBtn);
    layout->addLayout(bottomRow);

    auto rebuildLists = [this, tournamentId, tournament, headerLabel, currentList, combo, enrollBtn, withdrawBtn]() {
        headerLabel->setText(QString("Турнир: %1 (записано %2 из %3 обязательных)")
                                 .arg(QString::fromStdString(std::string(tournament->getTitle())))
                                 .arg(tournament->getParticipants().size())
                                 .arg(tournament->getMaxPlayers()));

        currentList->clear();
        for (const auto &member : tournament->getParticipants()) {
            if (member) {
                auto *item = makeOwned<QListWidgetItem>(currentList,
                                                        QString("ID %1 · %2%3")
                                                            .arg(member->getId())
                                                            .arg(QString::fromStdString(member->getFullName()))
                                                            .arg(member->isArchived() ? " [архив]" : ""));
                item->setData(Qt::UserRole, member->getId());
            }
        }
        if (currentList->count() > 0) {
            currentList->setCurrentRow(0);
        }

        combo->clear();
        for (const auto &member : _club->getPlayers()) {
            auto player = std::dynamic_pointer_cast<Player>(member);
            if (!player || player->isArchived()) {
                continue;
            }
            bool already = false;
            for (const auto &p : tournament->getParticipants()) {
                if (p && p->getId() == player->getId()) {
                    already = true;
                    break;
                }
            }
            if (!already) {
                combo->addItem(QString("ID %1 · %2 (рейтинг %3)")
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
        if (_club->enrollPlayer(tournamentId, playerId)) {
            logAction(QString("запись игрока %1 на турнир %2").arg(playerId).arg(tournamentId));
            autoPersist();
            refreshAll();
            rebuildLists();
            statusBar()->showMessage(QString("Игрок ID %1 записан.").arg(playerId), 4000);
        } else {
            QMessageBox::warning(&dialog, "Запись на турнир",
                                 "Не удалось: достигнуто обязательное число участников или игрок уже записан.");
        }
    });

    connect(withdrawBtn, &QPushButton::clicked, &dialog, [this, tournamentId, currentList, rebuildLists]() {
        if (isTournamentFinished(tournamentId) || !currentList->currentItem()) {
            return;
        }
        const int playerId = currentList->currentItem()->data(Qt::UserRole).toInt();
        if (_club->withdrawPlayer(tournamentId, playerId)) {
            logAction(QString("снятие игрока %1 с турнира %2").arg(playerId).arg(tournamentId));
            autoPersist();
            refreshAll();
            rebuildLists();
            statusBar()->showMessage("Игрок снят.", 4000);
        }
    });

    connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
}

void MainWindow::showTournamentInfo()
{
    const int tournamentId = selectedId(_tournamentsTab);
    if (tournamentId < 0) {
        message("Выберите турнир в таблице.");
        return;
    }

    auto tournament = _club->findTournamentById(tournamentId);
    if (!tournament) {
        message("Турнир не найден.");
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(QString("Турнир: %1")
                              .arg(QString::fromStdString(std::string(tournament->getTitle()))));
    dialog.resize(1120, 640);

    auto *mainLayout = makeOwned<QVBoxLayout>(&dialog);
    auto *summaryLabel = makeOwned<QLabel>(&dialog);
    mainLayout->addWidget(summaryLabel);

    auto *subTabs = makeOwned<QTabWidget>(&dialog);
    mainLayout->addWidget(subTabs, 1);

    auto *resultsPage = makeOwned<QWidget>(subTabs);
    auto *resultsLayout = makeOwned<QVBoxLayout>(resultsPage);
    auto *standingsTable = makeOwned<QTableWidget>(resultsPage);
    standingsTable->setColumnCount(5);
    standingsTable->setHorizontalHeaderLabels({"Место", "Шахматист", "Рейтинг", "Очки", "В / Н / П"});
    standingsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    standingsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    standingsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    standingsTable->verticalHeader()->setVisible(false);
    resultsLayout->addWidget(standingsTable);
    subTabs->addTab(resultsPage, "Результаты");

    auto *matchesPage = makeOwned<QWidget>(subTabs);
    auto *matchesLayout = makeOwned<QVBoxLayout>(matchesPage);
    auto *matchesTable = makeOwned<QTableWidget>(matchesPage);
    matchesTable->setColumnCount(6);
    matchesTable->setHorizontalHeaderLabels({"ID", "Дата", "Белые", "Чёрные", "Результат и причина", "Статус"});
    matchesTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    matchesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    matchesTable->setSelectionMode(QAbstractItemView::SingleSelection);
    matchesTable->verticalHeader()->setVisible(false);
    matchesLayout->addWidget(matchesTable, 1);

    auto *matchesBtnRow = makeManaged<QHBoxLayout>();
    auto *drawBtn = makeOwned<QPushButton>(matchesPage, "Жеребьёвка");
    matchesBtnRow->addWidget(drawBtn);
    matchesBtnRow->addStretch();
    matchesLayout->addLayout(matchesBtnRow);
    subTabs->addTab(matchesPage, "Партии");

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
    subTabs->addTab(bracketPage, "Сетка");

    auto *playersPage = makeOwned<QWidget>(subTabs);
    auto *playersLayout = makeOwned<QVBoxLayout>(playersPage);
    auto *playersTable = makeOwned<QTableWidget>(playersPage);
    playersTable->setColumnCount(3);
    playersTable->setHorizontalHeaderLabels({"ID", "ФИО", "Рейтинг (классика)"});
    playersTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    playersTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    playersTable->setSelectionMode(QAbstractItemView::SingleSelection);
    playersTable->verticalHeader()->setVisible(false);
    playersLayout->addWidget(playersTable, 1);

    auto *playersBtnRow = makeManaged<QHBoxLayout>();
    auto *managePlayersBtn = makeOwned<QPushButton>(playersPage, "Состав участников...");
    auto *formRosterBtn = makeOwned<QPushButton>(playersPage, "Сформировать");
    playersBtnRow->addWidget(managePlayersBtn);
    playersBtnRow->addWidget(formRosterBtn);
    playersBtnRow->addStretch();
    playersLayout->addLayout(playersBtnRow);
    subTabs->addTab(playersPage, "Шахматисты");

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
        for (const auto &member : tournament->getParticipants()) {
            if (member) {
                ++enrolledPlayersCount;
            }
        }

        const int requiredPlayersCount = tournament->getMaxPlayers();
        const bool rosterComplete = (enrolledPlayersCount == requiredPlayersCount) && (requiredPlayersCount >= 2);
        const bool formed = isTournamentFinished(tournamentId);
        const bool completed = isTournamentCompleted(tournament);

        const QString phaseText = completed
            ? QString("Завершён (%1/%2 партий сыграно)").arg(playedCount).arg(totalMatches)
            : (formed
                ? QString("Сформирован (%1/%2 партий сыграно)").arg(playedCount).arg(totalMatches)
                : QString("Набор состава (%1/%2 игроков)").arg(enrolledPlayersCount).arg(requiredPlayersCount));

        managePlayersBtn->setEnabled(!formed);
        formRosterBtn->setEnabled(!formed && rosterComplete);
        drawBtn->setEnabled(formed && !completed && enrolledPlayersCount >= 2 && unplayedCount == 0);

        summaryLabel->setText(
            QString("<b>%1</b> (ID %2) · Контроль: %3 · Система: %4 · Участники: %5/%6 · Статус: <b>%7</b>")
                .arg(QString::fromStdString(std::string(tournament->getTitle())))
                .arg(tournament->getId())
                .arg(timeControlName(tournament->getTimeControl()))
                .arg(QString::fromStdString(tournament->getSystem()->getName()))
                .arg(enrolledPlayersCount)
                .arg(requiredPlayersCount)
                .arg(phaseText));

        const auto standings = tournament->getStandings(true);
        standingsTable->setRowCount(static_cast<int>(standings.size()));
        for (int i = 0; i < static_cast<int>(standings.size()); ++i) {
            const auto &entry = standings[static_cast<size_t>(i)];
            const int rating = entry.player ? entry.player->getRatings().getClassical() : 0;
            const QString name = entry.player
                ? QString::fromStdString(entry.player->getFullName())
                : QString("—");

            auto *posItem = makeTableItem(QString("#%1").arg(i + 1));
            posItem->setData(Qt::UserRole, entry.player ? entry.player->getId() : -1);

            standingsTable->setItem(i, 0, posItem);
            standingsTable->setItem(i, 1, makeTableItem(name));
            standingsTable->setItem(i, 2, makeTableItem(QString::number(rating)));
            standingsTable->setItem(i, 3, makeTableItem(QString::number(entry.points)));
            standingsTable->setItem(i, 4, makeTableItem(
                                              QString("%1 / %2 / %3")
                                                  .arg(entry.wins)
                                                  .arg(entry.draws)
                                                  .arg(entry.losses)));
        }
        configureFixedTableWidget(standingsTable, {80, 290, 110, 90, 120});

        matchesTable->setRowCount(totalMatches);
        int matchRow = 0;
        for (const auto &m : tMatches) {
            if (!m) continue;

            const QString whiteName = m->getWhitePlayer()
                ? QString::fromStdString(m->getWhitePlayer()->getFullName())
                : QString("—");
            const QString blackName = m->getBlackPlayer()
                ? QString::fromStdString(m->getBlackPlayer()->getFullName())
                : QString("—");
            const QString resStr = matchResultLabel(*m);
            const QString stStr = m->getResult().isPlayed() ? QString("Сыграна") : QString("Не сыграна");

            auto *idItem = makeTableItem(QString::number(m->getId()));
            idItem->setData(Qt::UserRole, m->getId());

            matchesTable->setItem(matchRow, 0, idItem);
            matchesTable->setItem(matchRow, 1, makeTableItem(QString::fromStdString(m->getDate().toString())));
            matchesTable->setItem(matchRow, 2, makeTableItem(whiteName));
            matchesTable->setItem(matchRow, 3, makeTableItem(blackName));
            matchesTable->setItem(matchRow, 4, makeTableItem(resStr));
            matchesTable->setItem(matchRow, 5, makeTableItem(stStr));
            ++matchRow;
        }
        if (totalMatches > 0 && matchesTable->currentRow() < 0) {
            matchesTable->setCurrentCell(0, 0);
        }
        configureFixedTableWidget(matchesTable, {55, 150, 170, 170, 275, 105});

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
                "Партии текущего тура ещё не созданы. Сформируйте полный состав и нажмите «Жеребьёвка».");
            bracketColumnsLayout->addWidget(emptyLbl);
        } else {
            const auto stages = splitTournamentStages(tournament, validMatches);

            auto stageTitle = [&stages, tournament](int rIdx) -> QString {
                if (isKnockoutTournament(tournament)) {
                    const int n = static_cast<int>(stages[rIdx].size());
                    if (n == 1 && stages.size() > 1) return "Финал";
                    if (n == 2) return "1/2 финала";
                    if (n == 4) return "1/4 финала";
                    if (n == 8) return "1/8 финала";
                    return QString("Ступень %1").arg(rIdx + 1);
                }
                if (isRoundRobinTournament(tournament) || isSwissTournament(tournament)) {
                    return QString("Тур %1").arg(rIdx + 1);
                }
                return QString("Ступень %1").arg(rIdx + 1);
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
                    QString("<span style='font-size:15px; font-weight:700; color:#f2f1f7;'>%1%2</span>")
                        .arg(currentStageName)
                        .arg(isCurrentStage ? QString(" · текущий") : QString()));
                colLayout->addWidget(colTitle);

                for (const auto &m : stages[rIdx]) {
                    const int mid = m->getId();
                    const QString wName = m->getWhitePlayer()
                        ? QString::fromStdString(m->getWhitePlayer()->getFullName()) : QString("—");
                    const QString bName = m->getBlackPlayer()
                        ? QString::fromStdString(m->getBlackPlayer()->getFullName()) : QString("—");
                    const QString dateStr = QString::fromStdString(m->getDate().toString());
                    const bool played = m->getResult().isPlayed();
                    const QString statusShort = played
                        ? matchResultLabel(*m)
                        : QString("Не сыграна · нажмите для игры");

                    auto *cardBtn = makeOwned<QPushButton>(colWidget);
                    cardBtn->setFixedSize(280, 112);
                    cardBtn->setCursor(Qt::PointingHandCursor);
                    cardBtn->setText(
                        QString("#%1\nБ: %2\nЧ: %3\n%4")
                            .arg(mid)
                            .arg(wName, bName, statusShort));
                    cardBtn->setToolTip(
                        QString("<b>Партия #%1</b> (%2)<br>"
                                "<b>Белые:</b> %3<br>"
                                "<b>Чёрные:</b> %4<br>"
                                "<b>Дата:</b> %5<br>"
                                "<b>Статус:</b> %6")
                            .arg(mid)
                            .arg(currentStageName)
                            .arg(wName, bName, dateStr, statusShort));
                    cardBtn->setStyleSheet(played
                        ? "QPushButton { background-color: #967395; color: #ffffff; border: 1px solid #b592b4; "
                          "border-radius: 12px; padding: 10px 14px; text-align: left; font-weight: 500; }"
                          "QPushButton:hover { background-color: #ab86aa; }"
                        : "QPushButton { background-color: #8f6e8e; color: #f9f8fc; border: 1px solid #a988a8; "
                          "border-radius: 12px; padding: 10px 14px; text-align: left; font-weight: 500; }"
                          "QPushButton:hover { background-color: #a380a2; }");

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
        for (const auto &member : tournament->getParticipants()) {
            if (!member) continue;

            auto player = std::dynamic_pointer_cast<Player>(member);
            const int rating = player ? player->getRatings().getClassical() : member->getRatings().getClassical();

            auto *idItem = makeTableItem(QString::number(member->getId()));
            idItem->setData(Qt::UserRole, member->getId());

            playersTable->setItem(playerRow, 0, idItem);
            playersTable->setItem(playerRow, 1, makeTableItem(QString::fromStdString(member->getFullName())));
            playersTable->setItem(playerRow, 2, makeTableItem(QString::number(rating)));
            ++playerRow;
        }
        configureFixedTableWidget(playersTable, {75, 330, 165});
    };

    reloadTournamentView();

    connect(drawBtn, &QPushButton::clicked, &dialog, [this, &dialog, tournamentId, tournament, reloadTournamentView]() {
        if (!isTournamentFinished(tournamentId)) {
            QMessageBox::information(&dialog, "Состав не сформирован",
                                     "Сначала наберите обязательное число участников и нажмите «Сформировать».");
            return;
        }

        if (isTournamentCompleted(tournament)) {
            QMessageBox::information(&dialog, "Турнир завершён",
                                     "Все партии турнира уже сыграны, жеребьёвка больше не требуется.");
            reloadTournamentView();
            return;
        }

        for (const auto &m : tournament->getMatches()) {
            if (m && !m->getResult().isPlayed()) {
                QMessageBox::information(&dialog, "Текущий тур не завершён",
                                         "Сначала завершите все несыгранные партии текущего тура.");
                return;
            }
        }

        const auto pairs = generateDrawPairs(tournament);
        if (pairs.isEmpty()) {
            QMessageBox::information(&dialog, "Жеребьёвка",
                                     "Новых пар для следующего тура нет (турнир завершён).");
            reloadTournamentView();
            return;
        }

        const QDate baseDate = QDate::currentDate();
        int createdCount = 0;

        for (int idx = 0; idx < pairs.size(); ++idx) {
            const int wId = pairs[idx].first;
            const int bId = pairs[idx].second;
            if (wId <= 0 || bId <= 0 || wId == bId) {
                continue;
            }
            if (!_club->findPlayerById(wId) || !_club->findPlayerById(bId)) {
                continue;
            }

            const int newMatchId = _club->nextMatchId();
            const DateTime dt(baseDate.day(), baseDate.month(), baseDate.year(),
                              15 + (idx / 2), (idx % 2) * 30, 0);
            try {
                if (_club->createMatchInTournament(newMatchId, tournamentId, wId, bId, dt)) {
                    if (auto created = _club->findMatchById(newMatchId)) {
                        created->setTournamentId(tournamentId);
                    }
                    ++createdCount;
                }
            } catch (const ChessException &) {
            }
        }

        if (createdCount > 0) {
            logAction(QString("автожеребьёвка тура турнира ID=%1: создано партий %2")
                          .arg(tournamentId).arg(createdCount));
            autoPersist();
            refreshAll();
            reloadTournamentView();
            QMessageBox::information(&dialog, "Жеребьёвка завершена",
                                     QString("Создано партий текущего тура: %1").arg(createdCount));
        } else {
            QMessageBox::warning(&dialog, "Жеребьёвка",
                                 "Не удалось создать партии по жеребьёвке (возможно, у игроков пересечение в расписании).");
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

    connect(managePlayersBtn, &QPushButton::clicked, &dialog, [this, reloadTournamentView]() {
        _tournamentsTab.view->setFocus();
        enrollPlayer();
        reloadTournamentView();
    });

    connect(formRosterBtn, &QPushButton::clicked, &dialog, [this, &dialog, tournamentId, tournament, reloadTournamentView]() {
        if (isTournamentFinished(tournamentId)) {
            return;
        }
        int enrolled = 0;
        for (const auto &member : tournament->getParticipants()) {
            if (member) {
                ++enrolled;
            }
        }
        const int required = tournament->getMaxPlayers();
        if (enrolled != required || required < 2) {
            QMessageBox::warning(&dialog, "Неполный состав",
                                 QString("Для формирования турнира нужно записать ровно %1 игроков (сейчас %2).")
                                     .arg(required)
                                     .arg(enrolled));
            return;
        }
        if (QMessageBox::question(
                &dialog,
                "Сформировать турнир",
                QString("Сформировать турнир «%1» (ID %2) с составом участников (%3/%3)?\n"
                        "После формирования изменять состав участников нельзя.")
                    .arg(QString::fromStdString(std::string(tournament->getTitle())))
                    .arg(tournamentId)
                    .arg(required))
            != QMessageBox::Yes) {
            return;
        }

        _finishedTournaments.insert(tournamentId);
        logAction(QString("сформирован состав турнира ID=%1").arg(tournamentId));
        autoPersist();
        refreshAll();
        reloadTournamentView();
        statusBar()->showMessage(QString("Турнир ID %1 сформирован.").arg(tournamentId), 4000);
    });

    auto *closeRow = makeManaged<QHBoxLayout>();
    auto *closeBtn = makeOwned<QPushButton>(&dialog, "Закрыть");
    closeRow->addStretch();
    closeRow->addWidget(closeBtn);
    mainLayout->addLayout(closeRow);
    connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}

void MainWindow::addTraining()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Новая тренировка");
    dialog.resize(460, 340);

    auto *layout = makeOwned<QVBoxLayout>(&dialog);
    auto *form = makeManaged<QFormLayout>();

    auto *titleEdit = makeOwned<QLineEdit>(&dialog);
    titleEdit->setPlaceholderText("Например: Эндшпиль и расчёт");

    auto *topicEdit = makeOwned<QLineEdit>(&dialog, "Общая практика");

    auto *dateEdit = makeOwned<QDateEdit>(&dialog, QDate::currentDate());
    dateEdit->setCalendarPopup(true);
    dateEdit->setDisplayFormat("dd.MM.yyyy");
    if (auto *cal = dateEdit->calendarWidget()) {
        cal->setMaximumSize(320, 240);
        cal->setGridVisible(true);
    }

    auto *dayTypeLabel = makeOwned<QLabel>(&dialog);
    auto *timeEdit = makeOwned<QTimeEdit>(&dialog, QTime(17, 0));
    timeEdit->setDisplayFormat("HH:mm");

    auto *durationSpin = makeOwned<QSpinBox>(&dialog);
    durationSpin->setRange(15, 360);
    durationSpin->setSingleStep(15);
    durationSpin->setValue(90);

    auto *coachCombo = makeOwned<QComboBox>(&dialog);
    for (const auto &member : _club->getPlayers()) {
        auto coach = std::dynamic_pointer_cast<Coach>(member);
        if (coach && !coach->isArchived()) {
            coachCombo->addItem(QString("ID %1 · %2 [%3]")
                                    .arg(coach->getId())
                                    .arg(QString::fromStdString(coach->getFullName()))
                                    .arg(QString::fromStdString(coach->specializationsToString())),
                                coach->getId());
        }
    }

    if (coachCombo->count() == 0) {
        message("Сначала добавьте хотя бы одного активного тренера на вкладке «Тренеры».");
        return;
    }

    prepareSpinAndEditWidgets(&dialog);

    auto syncDayHint = [dayTypeLabel](const QDate &d) {
        const bool weekend = isWeekendDate(d);
        dayTypeLabel->setText(weekend
            ? "Выходной день (сб–вс) — ориентир: 10:00–17:00"
            : "Будний день (пн–пт) — ориентир: 17:00–21:00");
    };

    syncDayHint(dateEdit->date());
    connect(dateEdit, &QDateEdit::dateChanged, &dialog, syncDayHint);

    form->addRow("Название:", titleEdit);
    form->addRow("Тема:", topicEdit);
    form->addRow("Дата:", dateEdit);
    form->addRow("Расписание:", dayTypeLabel);
    form->addRow("Время тренировки:", timeEdit);
    form->addRow("Длительность (мин):", durationSpin);
    form->addRow("Тренер:", coachCombo);
    layout->addLayout(form);

    auto *buttons = makeOwned<QDialogButtonBox>(&dialog, QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [this, &dialog, titleEdit, coachCombo, dateEdit, timeEdit, durationSpin]() {
        if (titleEdit->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dialog, "Проверка", "Введите название тренировки.");
            return;
        }

        const int cId = coachCombo->currentData().toInt();
        const std::time_t newStart = toLocalEpoch(
            dateEdit->date().year(), dateEdit->date().month(), dateEdit->date().day(),
            timeEdit->time().hour(), timeEdit->time().minute(), 0);
        const std::time_t newEnd = newStart + static_cast<std::time_t>(durationSpin->value()) * 60;

        ScheduleSlot candidate;
        candidate.kind = ScheduleEventKind::Training;
        candidate.start = newStart;
        candidate.end = newEnd;
        candidate.memberIds = {cId};
        candidate.label = QString("Тренировка «%1»").arg(titleEdit->text().trimmed());

        const ScheduleConflict conflict = ScheduleValidator::findConflict(*_club, candidate);
        if (conflict.hasConflict) {
            QMessageBox::warning(&dialog, "Время занято", conflict.reason);
            return;
        }

        dialog.accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const int coachId = coachCombo->currentData().toInt();
    auto coach = std::dynamic_pointer_cast<Coach>(_club->findPlayerById(coachId));
    if (!coach || coach->isArchived()) {
        message("Тренер не найден или находится в архиве.");
        return;
    }

    const QString scheduleTag = QString("[%1 %2 · %3]")
                                  .arg(dateEdit->date().toString("dd.MM.yyyy"))
                                  .arg(timeEdit->time().toString("HH:mm"))
                                  .arg(isWeekendDate(dateEdit->date()) ? "выходной" : "будни");

    const QString combinedTopic = topicEdit->text().trimmed().isEmpty()
        ? scheduleTag
        : QString("%1 %2").arg(topicEdit->text().trimmed(), scheduleTag);

    try {
        const int id = _club->nextEventId();
        _club->addEvent(std::make_shared<TrainingSession>(
            id,
            titleEdit->text().trimmed().toStdString(),
            combinedTopic.toStdString(),
            durationSpin->value(),
            coach));

        logAction(QString("добавлена тренировка ID=%1 %2 (этап набора состава)").arg(id).arg(scheduleTag));
        autoPersist();
        refreshAll();
        statusBar()->showMessage(
            QString("Тренировка создана (ID %1) — сформируйте состав участников.").arg(id), 4000);
    } catch (const ChessException &e) {
        QMessageBox::warning(this, "Ошибка", e.what());
    }
}

void MainWindow::deleteTraining()
{
    const int id = selectedId(_trainingsTab);
    if (id < 0) {
        message("Выберите тренировку в таблице.");
        return;
    }

    if (isTrainingCompleted(id) || isTrainingCancelled(id)) {
        message("Удалить можно только не завершённую и не отменённую тренировку.");
        return;
    }

    if (QMessageBox::question(this, "Удаление", QString("Удалить тренировку ID %1?").arg(id))
        != QMessageBox::Yes) {
        return;
    }

    if (_club->removeEvent(id)) {
        _completedTrainings.remove(id);
        _cancelledTrainings.remove(id);
        formedTrainings().remove(id);
        logAction(QString("удалена тренировка ID=%1").arg(id));
        autoPersist();
        refreshAll();
        statusBar()->showMessage("Удалено.", 4000);
    } else {
        message("Тренировка не найдена.");
    }
}

void MainWindow::enrollTrainingPlayer()
{
    const int trainingId = selectedId(_trainingsTab);
    if (trainingId < 0) {
        message("Выберите тренировку в таблице.");
        return;
    }

    if (formedTrainings().contains(trainingId)) {
        message("Состав тренировки уже сформирован — изменять участников нельзя.");
        return;
    }

    if (isTrainingCompleted(trainingId) || isTrainingCancelled(trainingId)) {
        message("Нельзя менять состав завершённой или отменённой тренировки.");
        return;
    }

    std::shared_ptr<TrainingSession> training;
    for (const auto &event : _club->getEvents()) {
        auto candidate = std::dynamic_pointer_cast<TrainingSession>(event);
        if (candidate && candidate->getId() == trainingId && !candidate->isArchived()) {
            training = candidate;
            break;
        }
    }

    if (!training) {
        message("Тренировка не найдена.");
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle("Состав участников тренировки");
    dialog.resize(480, 390);

    auto *layout = makeOwned<QVBoxLayout>(&dialog);
    auto *headerLabel = makeOwned<QLabel>(&dialog);
    layout->addWidget(headerLabel);

    auto *currentList = makeOwned<QListWidget>(&dialog);
    layout->addWidget(makeOwned<QLabel>(&dialog, "Записанные участники:"));
    layout->addWidget(currentList, 1);

    auto *withdrawSelectedBtn = makeOwned<QPushButton>(&dialog, "Снять выбранного");
    auto *listActionRow = makeManaged<QHBoxLayout>();
    listActionRow->addStretch();
    listActionRow->addWidget(withdrawSelectedBtn);
    layout->addLayout(listActionRow);

    auto *combo = makeOwned<QComboBox>(&dialog);
    layout->addWidget(makeOwned<QLabel>(&dialog, "Добавить участника в состав:"));

    auto *addRow = makeManaged<QHBoxLayout>();
    auto *enrollBtn = makeOwned<QPushButton>(&dialog, "Записать");
    addRow->addWidget(combo, 1);
    addRow->addWidget(enrollBtn);
    layout->addLayout(addRow);

    auto *closeBtn = makeOwned<QPushButton>(&dialog, "Закрыть");
    auto *bottomRow = makeManaged<QHBoxLayout>();
    bottomRow->addStretch();
    bottomRow->addWidget(closeBtn);
    layout->addLayout(bottomRow);

    auto rebuildLists = [this, trainingId, training, headerLabel, currentList, combo, withdrawSelectedBtn, enrollBtn]() {
        headerLabel->setText(QString("Тренировка: %1 (участников %2)")
                                 .arg(QString::fromStdString(std::string(training->getTitle())))
                                 .arg(training->getParticipants().size()));

        currentList->clear();
        for (const auto &member : training->getParticipants()) {
            if (member) {
                auto *item = makeOwned<QListWidgetItem>(currentList,
                                                        QString("ID %1 · %2%3")
                                                            .arg(member->getId())
                                                            .arg(QString::fromStdString(member->getFullName()))
                                                            .arg(member->isArchived() ? " [архив]" : ""));
                item->setData(Qt::UserRole, member->getId());
            }
        }
        if (currentList->count() > 0) {
            currentList->setCurrentRow(0);
        }

        combo->clear();
        for (const auto &member : _club->getPlayers()) {
            if (!member || member->isArchived()) {
                continue;
            }
            bool already = false;
            for (const auto &p : training->getParticipants()) {
                if (p && p->getId() == member->getId()) {
                    already = true;
                    break;
                }
            }
            if (!already) {
                auto player = std::dynamic_pointer_cast<Player>(member);
                const QString roleTag = player
                    ? QString("рейтинг %1").arg(player->getRatings().getClassical())
                    : QString("тренер");
                combo->addItem(QString("ID %1 · %2 (%3)")
                                   .arg(member->getId())
                                   .arg(QString::fromStdString(member->getFullName()))
                                   .arg(roleTag),
                               member->getId());
            }
        }

        const bool locked = formedTrainings().contains(trainingId)
            || isTrainingCompleted(trainingId)
            || isTrainingCancelled(trainingId);
        withdrawSelectedBtn->setEnabled(!locked && currentList->currentItem() != nullptr);
        enrollBtn->setEnabled(!locked && combo->count() > 0);
    };

    rebuildLists();

    connect(enrollBtn, &QPushButton::clicked, &dialog, [this, &dialog, trainingId, training, combo, rebuildLists]() {
        if (formedTrainings().contains(trainingId) || combo->count() == 0) {
            return;
        }
        const int playerId = combo->currentData().toInt();

        std::time_t trStart = 0, trEnd = 0;
        QDate trDate;
        QTime trSt, trEt;
        if (parseTrainingSchedule(*training, trStart, trEnd, trDate, trSt, trEt)) {
            ScheduleSlot candidate;
            candidate.kind = ScheduleEventKind::Training;
            candidate.eventId = training->getId();
            candidate.start = trStart;
            candidate.end = trEnd;
            candidate.memberIds = {playerId};
            candidate.label = QString("Тренировка «%1»").arg(QString::fromStdString(std::string(training->getTitle())));

            const ScheduleConflict conflict = ScheduleValidator::findConflict(*_club, candidate);
            if (conflict.hasConflict) {
                QMessageBox::warning(&dialog, "Время занято", conflict.reason);
                return;
            }
        }

        std::string conflictReason;
        if (_club->enrollInTraining(trainingId, playerId, &conflictReason)) {
            logAction(QString("запись участника %1 на тренировку %2").arg(playerId).arg(trainingId));
            autoPersist();
            refreshAll();
            rebuildLists();
            statusBar()->showMessage(QString("Участник ID %1 записан.").arg(playerId), 4000);
        } else {
            QMessageBox::warning(&dialog, "Время занято",
                                 conflictReason.empty()
                                     ? QString("Не удалось записать участника.")
                                     : QString("Это время занято у выбранного участника."));
        }
    });

    connect(withdrawSelectedBtn, &QPushButton::clicked, &dialog, [this, trainingId, currentList, rebuildLists]() {
        if (formedTrainings().contains(trainingId)) {
            return;
        }
        auto *item = currentList->currentItem();
        if (!item) {
            return;
        }
        const int playerId = item->data(Qt::UserRole).toInt();
        if (_club->withdrawPlayer(trainingId, playerId)) {
            logAction(QString("снятие участника %1 с тренировки %2").arg(playerId).arg(trainingId));
            autoPersist();
            refreshAll();
            rebuildLists();
            statusBar()->showMessage(QString("Участник ID %1 снят.").arg(playerId), 4000);
        }
    });

    connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
}

void MainWindow::finishTraining()
{
    const int trainingId = selectedId(_trainingsTab);
    if (trainingId < 0) {
        message("Выберите тренировку в таблице.");
        return;
    }

    if (isTrainingCompleted(trainingId)) {
        message("Эта тренировка уже завершена и ELO уже начислено.");
        return;
    }

    if (isTrainingCancelled(trainingId)) {
        message("Отменённую тренировку нельзя завершить.");
        return;
    }

    std::shared_ptr<TrainingSession> training;
    for (const auto &event : _club->getEvents()) {
        auto candidate = std::dynamic_pointer_cast<TrainingSession>(event);
        if (candidate && candidate->getId() == trainingId) {
            training = candidate;
            break;
        }
    }

    if (!training) {
        message("Тренировка не найдена.");
        return;
    }

    if (!formedTrainings().contains(trainingId)) {
        message("Сначала сформируйте состав участников тренировки и нажмите «Сформировать».");
        return;
    }

    const int exp = training->getCoach() ? training->getCoach()->getExperienceYears() : 0;
    const int bonusElo = std::clamp(10 + (training->getDurationMinutes() / 45) * 3 + std::max(0, exp / 5) * 2,
                                    10, 25);

    int updatedCount = 0;
    QStringList summaryLines;

    for (const auto &member : training->getParticipants()) {
        auto player = std::dynamic_pointer_cast<Player>(member);
        if (!player) {
            continue;
        }

        const Ratings oldR = player->getRatings();
        player->setRatings(Ratings(
            std::clamp(oldR.getClassical() + bonusElo, 0, 3000),
            std::clamp(oldR.getRapid() + bonusElo, 0, 3000),
            std::clamp(oldR.getBlitz() + bonusElo, 0, 3000)));
        ++updatedCount;
        summaryLines.push_back(QString("· %1: +%2 ELO (классика %3)")
                                   .arg(QString::fromStdString(player->getFullName()))
                                   .arg(bonusElo)
                                   .arg(player->getRatings().getClassical()));
    }

    _completedTrainings.insert(trainingId);
    logAction(QString("завершена тренировка ID=%1, начислено +%2 ELO игрокам (%3)")
                  .arg(trainingId).arg(bonusElo).arg(updatedCount));
    autoPersist();
    refreshAll();

    QString msg = QString("Тренировка «%1» завершена!\nНачислено +%2 ELO каждому игроку (%3 чел.)")
                      .arg(QString::fromStdString(std::string(training->getTitle())))
                      .arg(bonusElo)
                      .arg(updatedCount);
    if (!summaryLines.isEmpty()) {
        msg += "\n\n" + summaryLines.join("\n");
    }
    QMessageBox::information(this, "Тренировка завершена", msg);
}

void MainWindow::cancelTraining()
{
    const int trainingId = selectedId(_trainingsTab);
    if (trainingId < 0) {
        message("Выберите тренировку в таблице.");
        return;
    }

    if (isTrainingCompleted(trainingId)) {
        message("Нельзя отменить уже завершённую тренировку.");
        return;
    }

    if (isTrainingCancelled(trainingId)) {
        message("Эта тренировка уже отменена.");
        return;
    }

    if (QMessageBox::question(this, "Отмена тренировки",
                              QString("Отменить тренировку ID %1? ELO начисляться не будет.")
                                  .arg(trainingId))
        != QMessageBox::Yes) {
        return;
    }

    _cancelledTrainings.insert(trainingId);
    logAction(QString("отменена тренировка ID=%1").arg(trainingId));
    autoPersist();
    refreshAll();
    statusBar()->showMessage(QString("Тренировка ID %1 отменена.").arg(trainingId), 4000);
}

void MainWindow::showTrainingDetails()
{
    const int trainingId = selectedId(_trainingsTab);
    if (trainingId < 0) {
        message("Выберите тренировку в таблице.");
        return;
    }

    std::shared_ptr<TrainingSession> training;
    for (const auto &event : _club->getEvents()) {
        auto candidate = std::dynamic_pointer_cast<TrainingSession>(event);
        if (candidate && candidate->getId() == trainingId) {
            training = candidate;
            break;
        }
    }

    if (!training) {
        message("Тренировка не найдена.");
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(QString("Тренировка: %1")
                              .arg(QString::fromStdString(std::string(training->getTitle()))));
    dialog.resize(740, 500);

    auto *mainLayout = makeOwned<QVBoxLayout>(&dialog);
    auto *summaryLabel = makeOwned<QLabel>(&dialog);
    mainLayout->addWidget(summaryLabel);

    auto *subTabs = makeOwned<QTabWidget>(&dialog);
    mainLayout->addWidget(subTabs, 1);

    auto *playersPage = makeOwned<QWidget>(subTabs);
    auto *playersLayout = makeOwned<QVBoxLayout>(playersPage);
    auto *playersTable = makeOwned<QTableWidget>(playersPage);
    playersTable->setColumnCount(3);
    playersTable->setHorizontalHeaderLabels({"ID", "Участник", "Рейтинг (классика)"});
    playersTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    playersTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    playersTable->setSelectionMode(QAbstractItemView::SingleSelection);
    playersTable->verticalHeader()->setVisible(false);
    playersLayout->addWidget(playersTable, 1);

    auto *playersBtnRow = makeManaged<QHBoxLayout>();
    auto *managePlayersBtn = makeOwned<QPushButton>(playersPage, "Состав участников...");
    auto *formRosterBtn = makeOwned<QPushButton>(playersPage, "Сформировать");
    playersBtnRow->addWidget(managePlayersBtn);
    playersBtnRow->addWidget(formRosterBtn);
    playersBtnRow->addStretch();
    playersLayout->addLayout(playersBtnRow);
    subTabs->addTab(playersPage, "Участники");

    auto *detailsPage = makeOwned<QWidget>(subTabs);
    auto *detailsLayout = makeOwned<QVBoxLayout>(detailsPage);
    auto *detailsView = makeOwned<QTextEdit>(detailsPage);
    detailsView->setReadOnly(true);
    detailsLayout->addWidget(detailsView, 1);
    subTabs->addTab(detailsPage, "Детали");

    auto reloadTrainingView = [this, trainingId, training, summaryLabel, playersTable,
                             detailsView, managePlayersBtn, formRosterBtn]() {
        const bool formed = formedTrainings().contains(trainingId);
        const bool closed = isTrainingCompleted(trainingId) || isTrainingCancelled(trainingId);
        const QString statusText = trainingStatusLabel(trainingId);
        const QString coachName = training->getCoach()
            ? QString::fromStdString(training->getCoach()->getFullName())
            : QString("не назначен");
        const QString specs = training->getCoach()
            ? QString::fromStdString(training->getCoach()->specializationsToString())
            : QString("—");
        const int exp = training->getCoach() ? training->getCoach()->getExperienceYears() : 0;
        const int bonusElo = std::clamp(10 + (training->getDurationMinutes() / 45) * 3 + std::max(0, exp / 5) * 2,
                                        10, 25);

        int enrolledCount = 0;
        for (const auto &member : training->getParticipants()) {
            if (member) {
                ++enrolledCount;
            }
        }

        managePlayersBtn->setEnabled(!formed && !closed);
        formRosterBtn->setEnabled(!formed && !closed && enrolledCount >= 1);

        summaryLabel->setText(
            QString("<b>%1</b> (ID %2) · Тренер: %3 · Длительность: %4 мин · Участники: %5 · Статус: <b>%6</b>")
                .arg(QString::fromStdString(std::string(training->getTitle())))
                .arg(trainingId)
                .arg(coachName)
                .arg(training->getDurationMinutes())
                .arg(enrolledCount)
                .arg(statusText));

        playersTable->setRowCount(enrolledCount);

        int row = 0;
        for (const auto &member : training->getParticipants()) {
            if (!member) continue;
            const int rating = member->getRatings().getClassical();
            auto *idItem = makeTableItem(QString::number(member->getId()));
            idItem->setData(Qt::UserRole, member->getId());

            playersTable->setItem(row, 0, idItem);
            playersTable->setItem(row, 1, makeTableItem(QString::fromStdString(member->getFullName())));
            playersTable->setItem(row, 2, makeTableItem(QString::number(rating)));
            ++row;
        }
        configureFixedTableWidget(playersTable, {75, 310, 165});

        QString detailsText = QString("Название: %1 (ID %2)\n"
                                       "Статус: %3\n"
                                       "Тема и расписание: %4\n"
                                       "Тренер: %5\n"
                                       "Специализации тренера: %6\n"
                                       "Длительность: %7 мин\n"
                                       "Бонус при завершении: +%8 ELO\n"
                                       "Количество участников: %9")
                                  .arg(QString::fromStdString(std::string(training->getTitle())))
                                  .arg(trainingId)
                                  .arg(statusText)
                                  .arg(QString::fromStdString(std::string(training->getTopic())))
                                  .arg(coachName)
                                  .arg(specs)
                                  .arg(training->getDurationMinutes())
                                  .arg(bonusElo)
                                  .arg(enrolledCount);
        detailsView->setPlainText(detailsText);
    };

    reloadTrainingView();

    connect(managePlayersBtn, &QPushButton::clicked, &dialog, [this, &dialog, trainingId, reloadTrainingView]() {
        if (formedTrainings().contains(trainingId) || isTrainingCompleted(trainingId) || isTrainingCancelled(trainingId)) {
            QMessageBox::information(&dialog, "Тренировка недоступна для изменений",
                                     "Нельзя менять состав сформированной, завершённой или отменённой тренировки.");
            return;
        }
        _trainingsTab.view->setFocus();
        enrollTrainingPlayer();
        reloadTrainingView();
    });

    connect(formRosterBtn, &QPushButton::clicked, &dialog, [this, &dialog, trainingId, training, reloadTrainingView]() {
        if (formedTrainings().contains(trainingId) || isTrainingCompleted(trainingId) || isTrainingCancelled(trainingId)) {
            return;
        }
        int enrolled = 0;
        for (const auto &member : training->getParticipants()) {
            if (member) {
                ++enrolled;
            }
        }
        if (enrolled < 1) {
            QMessageBox::warning(&dialog, "Пустой состав",
                                 "Сначала добавьте хотя бы одного участника в состав тренировки.");
            return;
        }
        if (QMessageBox::question(
                &dialog,
                "Сформировать тренировку",
                QString("Сформировать состав тренировки «%1» (ID %2), участников: %3?\n"
                        "После формирования изменять состав участников нельзя.")
                    .arg(QString::fromStdString(std::string(training->getTitle())))
                    .arg(trainingId)
                    .arg(enrolled))
            != QMessageBox::Yes) {
            return;
        }

        formedTrainings().insert(trainingId);
        logAction(QString("сформирован состав тренировки ID=%1").arg(trainingId));
        autoPersist();
        refreshAll();
        reloadTrainingView();
        statusBar()->showMessage(QString("Состав тренировки ID %1 сформирован.").arg(trainingId), 4000);
    });

    auto *closeRow = makeManaged<QHBoxLayout>();
    auto *closeBtn = makeOwned<QPushButton>(&dialog, "Закрыть");
    closeRow->addStretch();
    closeRow->addWidget(closeBtn);
    mainLayout->addLayout(closeRow);
    connect(closeBtn, &QPushButton::clicked, &dialog, &QDialog::accept);

    dialog.exec();
}

void MainWindow::addMatch()
{
    QVector<std::shared_ptr<Player>> allPlayers;
    for (const auto &member : _club->getPlayers()) {
        auto player = std::dynamic_pointer_cast<Player>(member);
        if (player && !player->isArchived()) {
            allPlayers.push_back(player);
        }
    }

    if (allPlayers.size() < 2) {
        message("Для создания партии нужно минимум 2 активных игрока на вкладке «Игроки».");
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle("Новая партия (вне турнира)");
    dialog.resize(440, 240);

    auto *layout = makeOwned<QVBoxLayout>(&dialog);
    auto *form = makeManaged<QFormLayout>();

    auto *whiteCombo = makeOwned<QComboBox>(&dialog);
    auto *blackCombo = makeOwned<QComboBox>(&dialog);
    for (const auto &p : allPlayers) {
        const QString label = QString("ID %1 · %2 (рейтинг %3)")
                                  .arg(p->getId())
                                  .arg(QString::fromStdString(p->getFullName()))
                                  .arg(p->getRatings().getClassical());
        whiteCombo->addItem(label, p->getId());
        blackCombo->addItem(label, p->getId());
    }
    if (blackCombo->count() > 1) {
        blackCombo->setCurrentIndex(1);
    }

    auto *dateEdit = makeOwned<QDateEdit>(&dialog, QDate::currentDate());
    dateEdit->setCalendarPopup(true);
    dateEdit->setDisplayFormat("dd.MM.yyyy");
    if (auto *cal = dateEdit->calendarWidget()) {
        cal->setMaximumSize(320, 240);
        cal->setGridVisible(true);
    }

    auto *timeEdit = makeOwned<QTimeEdit>(&dialog, QTime(15, 0));
    timeEdit->setDisplayFormat("HH:mm");

    prepareSpinAndEditWidgets(&dialog);

    form->addRow("Белые:", whiteCombo);
    form->addRow("Чёрные:", blackCombo);
    form->addRow("Дата:", dateEdit);
    form->addRow("Время:", timeEdit);
    layout->addLayout(form);

    auto *btnBox = makeOwned<QDialogButtonBox>(&dialog, QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(btnBox);
    connect(btnBox, &QDialogButtonBox::accepted, &dialog, [&dialog, whiteCombo, blackCombo]() {
        const int wId = whiteCombo->currentData().toInt();
        const int bId = blackCombo->currentData().toInt();
        if (wId == bId) {
            QMessageBox::warning(&dialog, "Проверка игроков",
                                 "Игрок не может сыграть партию сам с собой. Выберите разных игроков.");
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

    bool ok = false;
    const QStringList controls = {"Блиц (3:00)", "Рапид (10:00)", "Классика (30:00)"};
    const QString pick = QInputDialog::getItem(
        this, "Контроль времени", "Выберите контроль времени для партии:",
        controls, 1, false, &ok);
    if (!ok) {
        return;
    }

    Tournament::TimeControl chosenControl = Tournament::TimeControl::Rapid;
    if (pick.startsWith("Блиц")) chosenControl = Tournament::TimeControl::Blitz;
    else if (pick.startsWith("Классика")) chosenControl = Tournament::TimeControl::Classic;
    else chosenControl = Tournament::TimeControl::Rapid;

    const std::time_t startEpoch = toLocalEpoch(
        dateEdit->date().year(), dateEdit->date().month(), dateEdit->date().day(),
        timeEdit->time().hour(), timeEdit->time().minute(), 0);
    const std::time_t endEpoch = startEpoch + static_cast<std::time_t>(estimatedMatchDurationMin(chosenControl)) * 60;

    ScheduleSlot candidate;
    candidate.kind = ScheduleEventKind::Match;
    candidate.start = startEpoch;
    candidate.end = endEpoch;
    candidate.memberIds = {whiteId, blackId};
    candidate.label = QString("Партия вне турнира");

    const ScheduleConflict conflict = ScheduleValidator::findConflict(*_club, candidate);
    if (conflict.hasConflict) {
        QMessageBox::warning(this, "Время занято", conflict.reason);
        return;
    }

    const int id = _club->nextMatchId();
    const DateTime date(dateEdit->date().day(), dateEdit->date().month(), dateEdit->date().year(),
                        timeEdit->time().hour(), timeEdit->time().minute(), 0);

    try {
        auto white = std::dynamic_pointer_cast<Player>(_club->findPlayerById(whiteId));
        auto black = std::dynamic_pointer_cast<Player>(_club->findPlayerById(blackId));
        if (!white || !black) {
            message("Игроки не найдены.");
            return;
        }
        _club->createMatch(id, white, black, date);
        standaloneMatchControls().insert(id, chosenControl);

        logAction(QString("создана партия вне турнира ID=%1").arg(id));
        autoPersist();
        refreshAll();
        statusBar()->showMessage(QString("Партия создана, ID %1").arg(id), 4000);
    } catch (const ChessException &e) {
        QMessageBox::warning(this, "Ошибка создания партии", e.what());
    }
}

void MainWindow::playMatch()
{
    const int id = selectedId(_matchesTab);
    if (id < 0) {
        message("Выберите партию в таблице.");
        return;
    }

    auto match = _club->findMatchById(id);
    if (!match) {
        message("Партия не найдена.");
        return;
    }
    if (match->getWhitePlayer() && match->getBlackPlayer()
        && match->getWhitePlayer()->getId() == match->getBlackPlayer()->getId()) {
        message("Некорректная партия: игрок не может играть сам с собой.");
        return;
    }
    if (!match->hasGame()) {
        message("У этой партии нет истории ходов (она импортирована из старого формата).");
        return;
    }

    Tournament::TimeControl control = Tournament::TimeControl::Rapid;
    if (match->getTournamentId() > 0) {
        if (auto tournament = _club->findTournamentById(match->getTournamentId())) {
            control = tournament->getTimeControl();
        }
    } else if (standaloneMatchControls().contains(id)) {
        control = standaloneMatchControls().value(id);
    }

    GameDialog dialog(_club.get(), id, control, this);
    dialog.exec();
    ensureMatchHasReason(match);

    if (match->getTournamentId() > 0) {
        if (auto tournament = _club->findTournamentById(match->getTournamentId())) {
            if (isTournamentCompleted(tournament) && !eloAppliedTournaments().contains(tournament->getId())) {
                applyTournamentEloIfCompleted(tournament);
                logAction(QString("начислен/списан ELO за завершение турнира ID=%1").arg(tournament->getId()));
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
        message("Выберите партию в таблице.");
        return;
    }

    auto match = _club->findMatchById(id);
    if (!match) {
        message("Партия не найдена.");
        return;
    }

    if (match->getTournamentId() > 0 && !match->getResult().isPlayed()) {
        message("Несыгранную партию турнира можно удалить только при снятии участника или удалении турнира.");
        return;
    }

    if (QMessageBox::question(
            this,
            "Удаление",
            match->getResult().isPlayed()
                ? QString("Сыгранная партия ID %1 будет перемещена в архив. Продолжить?").arg(id)
                : QString("Удалить запланированную партию ID %1?").arg(id))
        != QMessageBox::Yes) {
        return;
    }

    if (_club->removeMatch(id)) {
        const bool movedToArchive = match->isArchived();
        if (!movedToArchive) {
            standaloneMatchControls().remove(id);
        }
        logAction(movedToArchive
            ? QString("партия ID=%1 перемещена в архив").arg(id)
            : QString("удалена партия ID=%1").arg(id));
        autoPersist();
        refreshAll();
        statusBar()->showMessage(movedToArchive ? "Партия перемещена в архив." : "Удалено.", 4000);
    } else {
        message("Партия не найдена.");
    }
}

void MainWindow::makeReport()
{
    try {
        const QString path = filePath(REPORT_FILE);
        StorageManager::generateReport(path.toStdString(), *_club);
        logAction("сформирован отчёт report.txt");
        statusBar()->showMessage("Отчёт записан в report.txt", 4000);
        openTextFileDialog("Отчёт клуба (report.txt)", path);
    } catch (const ChessException &e) {
        QMessageBox::warning(this, "Ошибка отчёта", e.what());
    }
}

void MainWindow::viewLog()
{
    openTextFileDialog("Журнал действий (journal.log)", filePath(LOG_FILE));
}

void MainWindow::applyBlueTheme()
{
    QPalette pal = qApp->palette();
    const QColor highlightBg("#744f76");
    const QColor highlightFg("#ffffff");
    pal.setColor(QPalette::Highlight, highlightBg);
    pal.setColor(QPalette::HighlightedText, highlightFg);
    qApp->setPalette(pal);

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

    qApp->setStyleSheet(style);
}