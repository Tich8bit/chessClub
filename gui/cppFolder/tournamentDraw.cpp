#include "tournamentDraw.h"

#include <QMap>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <ranges>
#include <type_traits>
#include <utility>

#include "elo.h"
#include "match.h"
#include "player.h"
#include "ratings.h"
#include "tournament.h"
#include "tournamentSystem.h"

namespace {

template <typename Enum>
constexpr auto toUnderlying(Enum e) noexcept
{
#if __cplusplus >= 202302L
    return std::to_underlying(e);
#else
    return static_cast<std::underlying_type_t<Enum>>(e);
#endif
}

struct SwissEntry {
    int id = -1;
    double points = 0.0;
    int rating = 0;
};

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

QString systemNameLower(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament || !tournament->getSystem()) {
        return {};
    }
    return QString::fromStdString(tournament->getSystem()->getName()).toLower();
}

bool isKnockoutTournament(const std::shared_ptr<Tournament> &tournament)
{
    const QString sysName = systemNameLower(tournament);
    return sysName.contains("knockout") || sysName.contains("плей-офф") || sysName.contains("выбыван");
}

bool isSwissTournament(const std::shared_ptr<Tournament> &tournament)
{
    const QString sysName = systemNameLower(tournament);
    return sysName.contains("swiss") || sysName.contains("швейц");
}

bool isRoundRobinTournament(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament || !tournament->getSystem()) {
        return false;
    }
    return !isKnockoutTournament(tournament) && !isSwissTournament(tournament);
}

int swissTargetRounds(int playerCount)
{
    if (playerCount < 2) {
        return 0;
    }
    const auto maxPossibleRounds = std::max(1, playerCount - 1);
    const auto autoRounds = std::max(1, static_cast<int>(std::ceil(std::log2(static_cast<double>(playerCount)))));
    return std::min(autoRounds, maxPossibleRounds);
}

int expectedSwissRoundMatches(int playerCount)
{
    return std::max(0, playerCount / 2);
}

qint64 unorderedPairKey(int a, int b)
{
    const auto lo = std::min(a, b);
    const auto hi = std::max(a, b);
    return (static_cast<qint64>(lo) << 32) | static_cast<qint64>(hi & 0xffffffff);
}

int selectSwissOpponent(const QVector<SwissEntry> &ranked, qsizetype startIdx,
                        const QSet<int> &pairedIds, const QSet<qint64> &existingUnordered,
                        bool allowRepeat)
{
    const auto a = ranked[startIdx].id;
    auto bestIdx = qsizetype{-1};
    auto bestScoreDiff = 1e9;
    auto bestRatingDiff = 1 << 30;

    for (qsizetype j = startIdx + 1; j < ranked.size(); ++j) {
        const auto b = ranked[j].id;
        if (pairedIds.contains(b)) {
            continue;
        }
        if (!allowRepeat && existingUnordered.contains(unorderedPairKey(a, b))) {
            continue;
        }
        const auto scoreDiff = std::abs(ranked[startIdx].points - ranked[j].points);
        const auto ratingDiff = std::abs(ranked[startIdx].rating - ranked[j].rating);
        if (scoreDiff < bestScoreDiff || (scoreDiff == bestScoreDiff && ratingDiff < bestRatingDiff)) {
            bestScoreDiff = scoreDiff;
            bestRatingDiff = ratingDiff;
            bestIdx = j;
        }
    }
    return static_cast<int>(bestIdx);
}

QPair<int, int> orientPairByBalance(int a, int b, const QMap<int, int> &colorBalance, int roundSalt)
{
    const auto balA = colorBalance.value(a, 0);
    const auto balB = colorBalance.value(b, 0);
    if (balA < balB) {
        return qMakePair(a, b);
    }
    if (balB < balA) {
        return qMakePair(b, a);
    }
    return ((roundSalt % 2) == 1) ? qMakePair(b, a) : qMakePair(a, b);
}

void rotateRoundRobinRing(QVector<int> &ring)
{
    const auto n = ring.size();
    const auto last = ring.last();
    for (qsizetype i = n - 1; i > 1; --i) {
        ring[i] = ring[i - 1];
    }
    ring[1] = last;
}

QVector<QVector<QPair<int, int>>> buildRoundRobinSchedule(const QVector<int> &playerIds)
{
    QVector<QVector<QPair<int, int>>> rounds;
    if (playerIds.size() < 2) {
        return rounds;
    }

    QVector<int> ring = playerIds;
    if (ring.size() % 2 != 0) {
        ring.push_back(-1);
    }

    const auto n = ring.size();
    const auto numRounds = n - 1;
    const auto half = n / 2;

    for (qsizetype r = 0; r < numRounds; ++r) {
        QVector<QPair<int, int>> roundPairs;
        for (qsizetype i = 0; i < half; ++i) {
            const auto a = ring[i];
            const auto b = ring[n - 1 - i];
            if (a <= 0 || b <= 0 || a == b) {
                continue;
            }
            const auto swapColors = (i == 0) ? ((r % 2) == 1) : (((r + i) % 2) == 1);
            roundPairs.push_back(swapColors ? qMakePair(b, a) : qMakePair(a, b));
        }
        if (!roundPairs.isEmpty()) {
            rounds.push_back(roundPairs);
        }
        rotateRoundRobinRing(ring);
    }

    return rounds;
}

int initialKnockoutStageSize(const std::shared_ptr<Tournament> &tournament, int matchCount)
{
    int baseCount = 0;
    if (tournament) {
        baseCount = std::max(static_cast<int>(tournament->getParticipants().size()),
                             tournament->getMaxPlayers());
    }
    if (baseCount >= 2) {
        int p = 2;
        while (p * 2 <= baseCount) {
            p *= 2;
        }
        return std::max(1, p / 2);
    }
    int p = 1;
    while (p * 2 <= matchCount) {
        p *= 2;
    }
    return std::max(1, p);
}

int expectedStageSizeForIndex(const std::shared_ptr<Tournament> &tournament, int matchCount, int stageIdx)
{
    int size = initialKnockoutStageSize(tournament, matchCount);
    for (int i = 0; i < stageIdx && size > 1; ++i) {
        size = std::max(1, size / 2);
    }
    return size;
}

int totalKnockoutStagesForTournament(const std::shared_ptr<Tournament> &tournament, int matchCount)
{
    int stagesCount = 0;
    int size = initialKnockoutStageSize(tournament, matchCount);
    while (size >= 1) {
        ++stagesCount;
        if (size == 1) {
            break;
        }
        size /= 2;
    }
    return std::max(1, stagesCount);
}

QVector<QVector<std::shared_ptr<Match>>> splitKnockoutStages(
    const std::shared_ptr<Tournament> &tournament,
    const QVector<std::shared_ptr<Match>> &validMatches)
{
    QVector<QVector<std::shared_ptr<Match>>> stages;
    if (validMatches.isEmpty()) {
        return stages;
    }

    int expectedSize = initialKnockoutStageSize(tournament, static_cast<int>(validMatches.size()));
    qsizetype idx = 0;
    while (idx < validMatches.size()) {
        const auto remaining = validMatches.size() - idx;
        const auto take = std::min(static_cast<qsizetype>(expectedSize), remaining);
        QVector<std::shared_ptr<Match>> stage;
        stage.reserve(take);
        for (qsizetype k = 0; k < take; ++k, ++idx) {
            stage.push_back(validMatches[idx]);
        }
        stages.push_back(stage);

        if (static_cast<int>(stage.size()) == expectedSize && expectedSize > 1) {
            expectedSize = std::max(1, expectedSize / 2);
        }
    }
    return stages;
}

QVector<QVector<std::shared_ptr<Match>>> splitByDisjointPlayers(
    const QVector<std::shared_ptr<Match>> &validMatches)
{
    QVector<QVector<std::shared_ptr<Match>>> stages;
    QVector<std::shared_ptr<Match>> currentRound;
    QSet<int> busyPlayers;

    for (const auto &m : validMatches) {
        const auto wId = (m && m->getWhitePlayer()) ? m->getWhitePlayer()->getId() : -1;
        const auto bId = (m && m->getBlackPlayer()) ? m->getBlackPlayer()->getId() : -1;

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

QVector<std::shared_ptr<Player>> activeTournamentPlayers(const std::shared_ptr<Tournament> &tournament)
{
    QVector<std::shared_ptr<Player>> players;
    if (!tournament) {
        return players;
    }
    for (const auto &player : tournament->getParticipants()) {
        if (player && !player->isArchived()) {
            players.push_back(player);
        }
    }
    return players;
}

QVector<std::shared_ptr<Player>> allTournamentParticipants(const std::shared_ptr<Tournament> &tournament)
{
    QVector<std::shared_ptr<Player>> players;
    if (!tournament) {
        return players;
    }
    for (const auto &player : tournament->getParticipants()) {
        if (player) {
            players.push_back(player);
        }
    }
    return players;
}

QVector<std::shared_ptr<Match>> validTournamentMatches(const std::shared_ptr<Tournament> &tournament)
{
    QVector<std::shared_ptr<Match>> validMatches;
    if (!tournament) {
        return validMatches;
    }
    for (const auto &m : tournament->getMatches()) {
        if (m && m->getWhitePlayer() && m->getBlackPlayer()) {
            validMatches.push_back(m);
        }
    }
    return validMatches;
}

int pickMatchWinnerForBracket(const std::shared_ptr<Match> &match,
                              const QVector<std::shared_ptr<Player>> &seeded)
{
    const auto wId = match->getWhitePlayer()->getId();
    const auto bId = match->getBlackPlayer()->getId();
    const bool wArch = match->getWhitePlayer()->isArchived();
    const bool bArch = match->getBlackPlayer()->isArchived();

    if (wArch && !bArch) {
        return bId;
    }
    if (bArch && !wArch) {
        return wId;
    }

    const auto ws = match->getResult().getWhiteScore();
    const auto bs = match->getResult().getBlackScore();
    if (ws > bs) {
        return wId;
    }
    if (bs > ws) {
        return bId;
    }

    auto ratingForId = [&seeded](int pid) {
        const auto it = std::ranges::find_if(seeded,
            [pid](const std::shared_ptr<Player> &p) { return p->getId() == pid; });
        return (it != seeded.end()) ? (*it)->getRatings().getClassical() : 0;
    };
    return ratingForId(wId) >= ratingForId(bId) ? wId : bId;
}

QVector<int> stageWinners(const QVector<std::shared_ptr<Match>> &stage,
                          const QVector<std::shared_ptr<Player>> &seeded)
{
    QVector<int> winners;
    winners.reserve(stage.size());
    for (const auto &m : stage) {
        if (!m || !m->getResult().isPlayed()) {
            return {};
        }
        winners.push_back(pickMatchWinnerForBracket(m, seeded));
    }
    return winners;
}

QVector<QPair<int, int>> pairAdjacentWinners(const QVector<int> &winners,
                                           const QSet<qint64> &existingUnordered)
{
    QVector<QPair<int, int>> pairs;
    for (const auto pairIdx : std::views::iota(qsizetype{0}, winners.size() / 2)) {
        const int a = winners[pairIdx * 2];
        const int b = winners[pairIdx * 2 + 1];
        if (a != b && !existingUnordered.contains(unorderedPairKey(a, b))) {
            pairs.push_back(qMakePair(a, b));
        }
    }
    return pairs;
}

QVector<QPair<int, int>> completeIncompleteKnockoutStage(
    const QVector<std::shared_ptr<Player>> &seeded,
    const QVector<QVector<std::shared_ptr<Match>>> &stages,
    int lastIdx,
    const QSet<qint64> &existingUnordered)
{
    QVector<int> contenders;
    if (lastIdx > 0) {
        contenders = stageWinners(stages[lastIdx - 1], seeded);
    } else {
        contenders.reserve(seeded.size());
        for (const auto &p : seeded) {
            if (p) {
                contenders.push_back(p->getId());
            }
        }
    }

    if (contenders.size() < 2) {
        return {};
    }

    QSet<int> usedInCurrentStage;
    for (const auto &m : stages[lastIdx]) {
        if (!m) {
            continue;
        }
        if (m->getWhitePlayer()) {
            usedInCurrentStage.insert(m->getWhitePlayer()->getId());
        }
        if (m->getBlackPlayer()) {
            usedInCurrentStage.insert(m->getBlackPlayer()->getId());
        }
    }

    QVector<int> remaining;
    remaining.reserve(contenders.size());
    for (const int pid : contenders) {
        if (!usedInCurrentStage.contains(pid)) {
            remaining.push_back(pid);
        }
    }

    QVector<QPair<int, int>> pairs;
    for (qsizetype i = 0; i + 1 < remaining.size(); i += 2) {
        const int a = remaining[i];
        const int b = remaining[i + 1];
        if (a != b && !existingUnordered.contains(unorderedPairKey(a, b))) {
            pairs.push_back(qMakePair(a, b));
        }
    }
    return pairs;
}

QVector<QPair<int, int>> generateKnockoutPairs(const std::shared_ptr<Tournament> &tournament,
                                              const QVector<std::shared_ptr<Player>> &players,
                                              const QVector<std::shared_ptr<Match>> &validMatches,
                                              const QSet<qint64> &existingUnordered)
{
    QVector<std::shared_ptr<Player>> seeded = players;
    std::ranges::sort(seeded,
                      [](const std::shared_ptr<Player> &lhs, const std::shared_ptr<Player> &rhs) {
                          return lhs->getRatings().getClassical() > rhs->getRatings().getClassical();
                      });

    if (validMatches.isEmpty()) {
        QVector<QPair<int, int>> pairs;
        const auto n = seeded.size();
        const auto half = n / 2;
        for (qsizetype i = 0; i < half; ++i) {
            const int a = seeded[i]->getId();
            const int b = seeded[n - 1 - i]->getId();
            if (a != b && !existingUnordered.contains(unorderedPairKey(a, b))) {
                pairs.push_back(qMakePair(a, b));
            }
        }
        return pairs;
    }

    const auto stages = tournament_draw::splitTournamentStages(tournament, validMatches);
    if (stages.isEmpty()) {
        return {};
    }

    const int lastIdx = static_cast<int>(stages.size()) - 1;
    const auto &lastStage = stages.last();
    const int expectedSize = expectedStageSizeForIndex(
        tournament, static_cast<int>(validMatches.size()), lastIdx);

    if (static_cast<int>(lastStage.size()) < expectedSize) {
        return completeIncompleteKnockoutStage(seeded, stages, lastIdx, existingUnordered);
    }

    if (expectedSize <= 1) {
        return {};
    }

    const QVector<int> winners = stageWinners(lastStage, seeded);
    if (winners.size() < 2) {
        return {};
    }
    return pairAdjacentWinners(winners, existingUnordered);
}

QVector<SwissEntry> buildRankedSwissEntries(const std::shared_ptr<Tournament> &tournament,
                                           const QVector<std::shared_ptr<Player>> &players,
                                           const QSet<int> &excludedIds)
{
    QVector<SwissEntry> ranked;
    ranked.reserve(players.size());

    QMap<int, int> playerRating;
    QSet<int> eligibleIds;
    for (const auto &p : players) {
        if (!p || excludedIds.contains(p->getId())) {
            continue;
        }
        playerRating[p->getId()] = p->getRatings().getClassical();
        eligibleIds.insert(p->getId());
    }

    const auto standings = tournament->getStandings(true);
    QSet<int> seenIds;
    for (const auto &st : standings) {
        if (!st.player) {
            continue;
        }
        const int pid = st.player->getId();
        if (eligibleIds.contains(pid) && !seenIds.contains(pid)) {
            ranked.push_back({pid, st.points, playerRating.value(pid, 1200)});
            seenIds.insert(pid);
        }
    }
    for (const auto &p : players) {
        if (p && eligibleIds.contains(p->getId()) && !seenIds.contains(p->getId())) {
            ranked.push_back({p->getId(), 0.0, p->getRatings().getClassical()});
        }
    }

    std::ranges::stable_sort(ranked,
                             [](const SwissEntry &lhs, const SwissEntry &rhs) {
                                 if (lhs.points != rhs.points) {
                                     return lhs.points > rhs.points;
                                 }
                                 return lhs.rating > rhs.rating;
                             });
    return ranked;
}

QVector<QPair<int, int>> pairSwissPool(const QVector<SwissEntry> &ranked,
                                     const QMap<int, int> &colorBalance,
                                     int roundSalt,
                                     const QSet<qint64> &existingUnordered,
                                     int maxPairs)
{
    QVector<QPair<int, int>> pairs;
    if (maxPairs <= 0 || ranked.size() < 2) {
        return pairs;
    }

    QSet<int> pairedIds;
    for (const auto idx : std::views::iota(qsizetype{0}, ranked.size())) {
        if (static_cast<int>(pairs.size()) >= maxPairs) {
            break;
        }
        const auto a = ranked[idx].id;
        if (pairedIds.contains(a)) {
            continue;
        }
        auto bestIdx = selectSwissOpponent(ranked, idx, pairedIds, existingUnordered, false);
        if (bestIdx < 0) {
            bestIdx = selectSwissOpponent(ranked, idx, pairedIds, existingUnordered, true);
        }
        if (bestIdx >= 0) {
            const auto b = ranked[bestIdx].id;
            pairedIds.insert(a);
            pairedIds.insert(b);
            pairs.push_back(orientPairByBalance(a, b, colorBalance, roundSalt + static_cast<int>(pairs.size())));
        }
    }
    return pairs;
}

QVector<QPair<int, int>> generateSwissPairs(const std::shared_ptr<Tournament> &tournament,
                                           const QVector<std::shared_ptr<Player>> &players,
                                           const QVector<std::shared_ptr<Match>> &validMatches,
                                           const QSet<qint64> &existingUnordered,
                                           const QMap<int, int> &colorBalance)
{
    const auto targetRounds = swissTargetRounds(static_cast<int>(players.size()));
    const int expectedPerRound = expectedSwissRoundMatches(static_cast<int>(players.size()));
    if (targetRounds <= 0 || expectedPerRound <= 0) {
        return {};
    }

    const auto stages = tournament_draw::splitTournamentStages(tournament, validMatches);
    if (!stages.isEmpty()) {
        const auto &lastStage = stages.last();
        const int lastSize = static_cast<int>(lastStage.size());
        if (lastSize < expectedPerRound) {
            QSet<int> busyInCurrentRound;
            for (const auto &m : lastStage) {
                if (!m) {
                    continue;
                }
                if (m->getWhitePlayer()) {
                    busyInCurrentRound.insert(m->getWhitePlayer()->getId());
                }
                if (m->getBlackPlayer()) {
                    busyInCurrentRound.insert(m->getBlackPlayer()->getId());
                }
            }

            const QVector<SwissEntry> remainingRanked = buildRankedSwissEntries(
                tournament, players, busyInCurrentRound);
            const int missingPairs = expectedPerRound - lastSize;
            const int currentRoundIdx = std::max(0, static_cast<int>(stages.size()) - 1);
            return pairSwissPool(remainingRanked, colorBalance, currentRoundIdx, existingUnordered, missingPairs);
        }
    }

    const int completedRounds = static_cast<int>(stages.size());
    if (completedRounds >= targetRounds) {
        return {};
    }

    const QVector<SwissEntry> ranked = buildRankedSwissEntries(tournament, players, {});
    return pairSwissPool(ranked, colorBalance, completedRounds, existingUnordered, expectedPerRound);
}

QVector<QPair<int, int>> generateRoundRobinPairs(const QVector<std::shared_ptr<Player>> &players,
                                                const QSet<qint64> &existingUnordered)
{
    QVector<int> playerIds;
    playerIds.reserve(players.size());
    for (const auto &p : players) {
        if (p) {
            playerIds.push_back(p->getId());
        }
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
    return {};
}

bool isFullKnockoutCompleted(const std::shared_ptr<Tournament> &tournament,
                             const QVector<std::shared_ptr<Match>> &validMatches)
{
    const auto stages = tournament_draw::splitTournamentStages(tournament, validMatches);
    const int requiredStages = totalKnockoutStagesForTournament(
        tournament, static_cast<int>(validMatches.size()));
    if (requiredStages <= 1 || static_cast<int>(stages.size()) != requiredStages) {
        return false;
    }

    for (int i = 0; i < requiredStages; ++i) {
        const int expectedSize = expectedStageSizeForIndex(
            tournament, static_cast<int>(validMatches.size()), i);
        if (static_cast<int>(stages[i].size()) != expectedSize) {
            return false;
        }
    }

    return stages.last().size() == 1;
}

} // namespace

namespace tournament_draw {

QSet<int> &eloAppliedTournaments()
{
    static QSet<int> set;
    return set;
}

QVector<QVector<std::shared_ptr<Match>>> splitTournamentStages(
    const std::shared_ptr<Tournament> &tournament,
    const QVector<std::shared_ptr<Match>> &validMatches)
{
    if (validMatches.isEmpty()) {
        return {};
    }
    if (isKnockoutTournament(tournament)) {
        return splitKnockoutStages(tournament, validMatches);
    }
    if (isRoundRobinTournament(tournament) || isSwissTournament(tournament)) {
        return splitByDisjointPlayers(validMatches);
    }

    QVector<QVector<std::shared_ptr<Match>>> stages;
    const auto nPlayers = static_cast<int>(tournament ? tournament->getParticipants().size() : 0);
    const auto stageChunk = std::max(1, nPlayers / 2);
    qsizetype idx = 0;
    while (idx < validMatches.size()) {
        const auto take = std::min(static_cast<qsizetype>(stageChunk), validMatches.size() - idx);
        QVector<std::shared_ptr<Match>> stage;
        for (qsizetype k = 0; k < take; ++k, ++idx) {
            stage.push_back(validMatches[idx]);
        }
        stages.push_back(stage);
    }
    return stages;
}

QVector<QPair<int, int>> generateDrawPairs(const std::shared_ptr<Tournament> &tournament)
{
    const bool knockout = isKnockoutTournament(tournament);
    const bool roundRobin = isRoundRobinTournament(tournament);
    const bool swiss = isSwissTournament(tournament);
    const QVector<std::shared_ptr<Player>> players = (knockout || roundRobin || swiss)
        ? allTournamentParticipants(tournament)
        : activeTournamentPlayers(tournament);

    if (players.size() < 2) {
        return {};
    }

    const QVector<std::shared_ptr<Match>> validMatches = validTournamentMatches(tournament);
    for (const auto &m : validMatches) {
        if (!m->getResult().isPlayed()) {
            return {};
        }
    }

    QSet<qint64> existingUnordered;
    QMap<int, int> colorBalance;
    for (const auto &p : players) {
        colorBalance[p->getId()] = 0;
    }
    for (const auto &m : validMatches) {
        const auto wId = m->getWhitePlayer()->getId();
        const auto bId = m->getBlackPlayer()->getId();
        existingUnordered.insert(unorderedPairKey(wId, bId));
        colorBalance[wId] = colorBalance.value(wId, 0) + 1;
        colorBalance[bId] = colorBalance.value(bId, 0) - 1;
    }

    if (knockout) {
        return generateKnockoutPairs(tournament, players, validMatches, existingUnordered);
    }
    if (swiss) {
        return generateSwissPairs(tournament, players, validMatches, existingUnordered, colorBalance);
    }
    return generateRoundRobinPairs(players, existingUnordered);
}

bool isTournamentCompleted(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament) {
        return false;
    }

    const QVector<std::shared_ptr<Match>> validMatches = validTournamentMatches(tournament);
    if (validMatches.isEmpty()) {
        return false;
    }

    for (const auto &m : validMatches) {
        if (!m->getResult().isPlayed()) {
            return false;
        }
    }

    if (isKnockoutTournament(tournament)) {
        return isFullKnockoutCompleted(tournament, validMatches);
    }

    if (isSwissTournament(tournament)) {
        const auto playerCount = static_cast<int>(allTournamentParticipants(tournament).size());
        const auto targetRounds = swissTargetRounds(playerCount);
        const int expectedPerRound = expectedSwissRoundMatches(playerCount);
        const auto stages = splitTournamentStages(tournament, validMatches);
        int fullRounds = 0;
        for (const auto &st : stages) {
            if (static_cast<int>(st.size()) >= expectedPerRound && expectedPerRound > 0) {
                ++fullRounds;
            }
        }
        if (targetRounds > 0 && fullRounds >= targetRounds) {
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

    const auto tid = tournament->getId();
    if (eloAppliedTournaments().contains(tid)) {
        return;
    }

    QVector<std::shared_ptr<Player>> players;
    QMap<int, double> actualPoints;
    QMap<int, int> gamesPlayed;
    QMap<int, int> initialRating;

    const auto disc = disciplineForControl(tournament->getTimeControl());
    const auto k = Elo::kFactor(static_cast<int>(toUnderlying(tournament->getTimeControl())));

    for (const auto &player : tournament->getParticipants()) {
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
        const auto wId = m->getWhitePlayer()->getId();
        const auto bId = m->getBlackPlayer()->getId();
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
        const auto pid = p->getId();
        const auto gp = gamesPlayed.value(pid, 0);
        if (gp <= 0) {
            continue;
        }

        const auto rSelf = initialRating.value(pid, 1200);
        auto expectedSum = 0.0;
        for (const auto &opp : players) {
            if (opp->getId() == pid) {
                continue;
            }
            const auto rOpp = initialRating.value(opp->getId(), 1200);
            expectedSum += 1.0 / (1.0 + std::pow(10.0, (rOpp - rSelf) / 400.0));
        }

        const auto scale = static_cast<double>(gp) / std::max(1, static_cast<int>(players.size()) - 1);
        const auto delta = static_cast<int>(std::lround(k * (actualPoints.value(pid, 0.0) - expectedSum * scale)));
        p->setRatings(applyDeltaByDiscipline(p->getRatings(), disc, delta));
    }

    eloAppliedTournaments().insert(tid);
}

}