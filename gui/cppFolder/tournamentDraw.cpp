#include "tournamentDraw.h"

#include <QMap>
#include <algorithm>
#include <cmath>

#include "elo.h"
#include "match.h"
#include "player.h"
#include "ratings.h"
#include "tournament.h"
#include "tournamentSystem.h"

namespace {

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
    return sysName.contains("knockout") || sysName.contains("олимп")
        || sysName.contains("плей-офф") || sysName.contains("выбыван");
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

void rotateRoundRobinRing(QVector<int> &ring)
{
    const int n = ring.size();
    const int last = ring.last();
    for (int i = n - 1; i > 1; --i) {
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
        rotateRoundRobinRing(ring);
    }

    return rounds;
}

int initialKnockoutStageSize(const std::shared_ptr<Tournament> &tournament, int matchCount)
{
    if (tournament && tournament->getParticipants().size() >= 2) {
        const int n = static_cast<int>(tournament->getParticipants().size());
        int p = 2;
        while (p * 2 <= n) {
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

QVector<QVector<std::shared_ptr<Match>>> splitKnockoutStages(
    const std::shared_ptr<Tournament> &tournament,
    const QVector<std::shared_ptr<Match>> &validMatches)
{
    QVector<QVector<std::shared_ptr<Match>>> stages;
    int expectedSize = initialKnockoutStageSize(tournament, static_cast<int>(validMatches.size()));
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

QVector<QVector<std::shared_ptr<Match>>> splitByDisjointPlayers(
    const QVector<std::shared_ptr<Match>> &validMatches)
{
    QVector<QVector<std::shared_ptr<Match>>> stages;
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

QVector<std::shared_ptr<Player>> activeTournamentPlayers(const std::shared_ptr<Tournament> &tournament)
{
    QVector<std::shared_ptr<Player>> players;
    if (!tournament) {
        return players;
    }
    for (const auto &member : tournament->getParticipants()) {
        auto player = std::dynamic_pointer_cast<Player>(member);
        if (player && !player->isArchived()) {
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

int pickMatchWinnerOrHigherRated(const std::shared_ptr<Match> &match,
                                 const QVector<std::shared_ptr<Player>> &seeded)
{
    const int wId = match->getWhitePlayer()->getId();
    const int bId = match->getBlackPlayer()->getId();
    const double ws = match->getResult().getWhiteScore();
    const double bs = match->getResult().getBlackScore();
    if (ws > bs) {
        return wId;
    }
    if (bs > ws) {
        return bId;
    }

    auto ratingForId = [&seeded](int pid) {
        const auto it = std::find_if(seeded.begin(), seeded.end(),
            [pid](const std::shared_ptr<Player> &p) { return p->getId() == pid; });
        return (it != seeded.end()) ? (*it)->getRatings().getClassical() : 0;
    };
    return ratingForId(wId) >= ratingForId(bId) ? wId : bId;
}

QVector<QPair<int, int>> generateKnockoutPairs(const std::shared_ptr<Tournament> &tournament,
                                              const QVector<std::shared_ptr<Player>> &players,
                                              const QVector<std::shared_ptr<Match>> &validMatches,
                                              const QSet<qint64> &existingUnordered)
{
    QVector<QPair<int, int>> pairs;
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

    const auto stages = tournament_draw::splitTournamentStages(tournament, validMatches);
    if (stages.isEmpty() || stages.last().size() < 2) {
        return pairs;
    }

    QVector<int> winners;
    for (const auto &m : stages.last()) {
        winners.push_back(pickMatchWinnerOrHigherRated(m, seeded));
    }

    for (int i = 0; i + 1 < winners.size(); i += 2) {
        const int a = winners[i];
        const int b = winners[i + 1];
        if (a != b && !existingUnordered.contains(unorderedPairKey(a, b))) {
            pairs.push_back(qMakePair(a, b));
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
    QVector<QPair<int, int>> pairs;
    const int targetRounds = swissTargetRounds(static_cast<int>(players.size()));
    const int completedRounds = static_cast<int>(tournament_draw::splitTournamentStages(tournament, validMatches).size());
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

QVector<QPair<int, int>> generateRoundRobinPairs(const QVector<std::shared_ptr<Player>> &players,
                                                const QSet<qint64> &existingUnordered)
{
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
    return {};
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
    const QVector<std::shared_ptr<Player>> players = activeTournamentPlayers(tournament);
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
        const int wId = m->getWhitePlayer()->getId();
        const int bId = m->getBlackPlayer()->getId();
        existingUnordered.insert(unorderedPairKey(wId, bId));
        colorBalance[wId] = colorBalance.value(wId, 0) + 1;
        colorBalance[bId] = colorBalance.value(bId, 0) - 1;
    }

    if (isKnockoutTournament(tournament)) {
        return generateKnockoutPairs(tournament, players, validMatches, existingUnordered);
    }
    if (isSwissTournament(tournament)) {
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
        const auto stages = splitTournamentStages(tournament, validMatches);
        if (!stages.isEmpty() && stages.last().size() == 1 && stages.size() > 1) {
            return true;
        }
    }

    if (isSwissTournament(tournament)) {
        const int playerCount = static_cast<int>(tournament->getParticipants().size());
        const int targetRounds = swissTargetRounds(playerCount);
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
            expectedSum += 1.0 / (1.0 + std::pow(10.0, (rOpp - rSelf) / 400.0));
        }

        const double scale = static_cast<double>(gp) / std::max(1, static_cast<int>(players.size()) - 1);
        const int delta = static_cast<int>(std::lround(k * (actualPoints.value(pid, 0.0) - expectedSum * scale)));
        p->setRatings(applyDeltaByDiscipline(p->getRatings(), disc, delta));
    }

    eloAppliedTournaments().insert(tid);
}

} // namespace tournament_draw