#include "tournamentDraw.h"

#include <QMap>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <ranges>
#include <type_traits>
#include <utility>
#include "knockoutSystem.h"
#include "roundRobinSystem.h"
#include "swissSystem.h"
#include "elo.h"
#include "match.h"
#include "player.h"
#include "ratings.h"
#include "tournament.h"
#include "tournamentSystem.h"

namespace {

template <typename Enum>
constexpr auto toUnderlying(Enum value) noexcept
{
#if defined(__cpp_lib_to_underlying) && __cpp_lib_to_underlying >= 202102L
    return std::to_underlying(value);
#else
    return static_cast<std::underlying_type_t<Enum>>(value);
#endif
}

struct SwissEntry {
    int id = -1;
    double points = 0.0;
    int rating = 0;
};

struct RoundRobinConfig {
    int circles = 1;
    bool alternateColors = true;
};

struct SwissConfig {
    int rounds = 5;
    bool avoidRematches = true;
};

QMap<int, QMap<int, tournament_draw::TournamentEloEntry>> &eloHistoryStore()
{
    static QMap<int, QMap<int, tournament_draw::TournamentEloEntry>> store;
    return store;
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

QString systemNameLower(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament || !tournament->getSystem()) {
        return {};
    }
    return QString::fromStdString(tournament->getSystem()->getName()).toLower();
}

bool isKnockoutTournament(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament || !tournament->getSystem()) {
        return false;
    }
    if (tournament->getSystem()->getTypeId() == 2) {
        return true;
    }
    const QString sysName = systemNameLower(tournament);
    return sysName.contains("knockout") || sysName.contains("плей-офф") || sysName.contains("выбыван");
}

bool hasKnockoutThirdPlaceMatch(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament || !tournament->getSystem()) {
        return false;
    }
    if (const auto *ko = dynamic_cast<const KnockoutSystem *>(tournament->getSystem().get())) {
        return ko->hasThirdPlaceMatch();
    }
    return false;
}

bool isSwissTournament(const std::shared_ptr<Tournament> &tournament)
{
    if (!tournament || !tournament->getSystem()) {
        return false;
    }
    if (tournament->getSystem()->getTypeId() == 1) {
        return true;
    }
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

RoundRobinConfig resolveRoundRobinConfig(const std::shared_ptr<Tournament> &tournament)
{
    RoundRobinConfig cfg;
    if (!tournament || !tournament->getSystem()) {
        return cfg;
    }
    if (const auto *rr = dynamic_cast<const RoundRobinSystem *>(tournament->getSystem().get())) {
        cfg.circles = std::max(1, rr->circlesCount());
        cfg.alternateColors = rr->alternateColors();
    }
    return cfg;
}

SwissConfig resolveSwissConfig(const std::shared_ptr<Tournament> &tournament, int playerCount)
{
    SwissConfig cfg;
    if (playerCount < 2) {
        cfg.rounds = 0;
        return cfg;
    }
    const auto autoRounds = std::max(1, static_cast<int>(std::ceil(std::log2(static_cast<double>(playerCount)))));
    cfg.rounds = autoRounds;

    if (tournament && tournament->getSystem()) {
        if (const auto *sw = dynamic_cast<const SwissSystem *>(tournament->getSystem().get())) {
            cfg.rounds = std::max(1, sw->roundsCount());
            cfg.avoidRematches = sw->avoidRematches();
        }
    }
    return cfg;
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
                        bool avoidRematches)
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
        if (avoidRematches && existingUnordered.contains(unorderedPairKey(a, b))) {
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

QVector<QPair<int, int>> buildSingleCircleMatches(const QVector<int> &playerIds,
                                                   int circleIdx,
                                                   bool alternateColors)
{
    QVector<QPair<int, int>> circleMatches;
    if (playerIds.size() < 2) {
        return circleMatches;
    }

    QVector<int> ring = playerIds;
    if (ring.size() % 2 != 0) {
        ring.push_back(-1);
    }

    const auto n = ring.size();
    const auto numRounds = n - 1;
    const auto half = n / 2;
    const bool invertCircleColors = alternateColors && ((circleIdx % 2) == 1);

    for (qsizetype r = 0; r < numRounds; ++r) {
        for (qsizetype i = 0; i < half; ++i) {
            const auto a = ring[i];
            const auto b = ring[n - 1 - i];
            if (a <= 0 || b <= 0 || a == b) {
                continue;
            }
            const bool swapInRound = (i == 0) ? ((r % 2) == 1) : (((r + i) % 2) == 1);
            const bool finalSwap = (swapInRound != invertCircleColors);
            circleMatches.push_back(finalSwap ? qMakePair(b, a) : qMakePair(a, b));
        }
        rotateRoundRobinRing(ring);
    }

    return circleMatches;
}

QVector<QVector<QPair<int, int>>> buildRoundRobinBlocks(const QVector<int> &playerIds,
                                                          const RoundRobinConfig &cfg)
{
    QVector<QVector<QPair<int, int>>> blocks;
    blocks.reserve(cfg.circles);
    for (int c = 0; c < cfg.circles; ++c) {
        auto matches = buildSingleCircleMatches(playerIds, c, cfg.alternateColors);
        if (!matches.isEmpty()) {
            blocks.push_back(std::move(matches));
        }
    }
    return blocks;
}

int initialKnockoutMatchesCount(const std::shared_ptr<Tournament> &tournament, int matchCount)
{
    int participantsCount = 0;
    if (tournament) {
        participantsCount = std::max(static_cast<int>(tournament->getParticipants().size()),
                                     tournament->getMaxPlayers());
    }
    if (participantsCount >= 2) {
        int bracketSize = 2;
        while (bracketSize * 2 <= participantsCount) {
            bracketSize *= 2;
        }
        return std::max(1, bracketSize / 2);
    }

    if (matchCount >= 4) {
        int p = 1;
        while (p * 2 <= matchCount) {
            p *= 2;
        }
        return std::max(1, p);
    }
    return std::max(1, matchCount);
}

int knockoutRoundMatchesForIndex(const std::shared_ptr<Tournament> &tournament, int matchCount, int roundIdx)
{
    int matchesInRound = initialKnockoutMatchesCount(tournament, matchCount);
    for (int i = 0; i < roundIdx; ++i) {
        if (matchesInRound <= 1) {
            break;
        }
        matchesInRound = std::max(1, matchesInRound / 2);
    }
    return matchesInRound;
}

int totalKnockoutRoundsCount(const std::shared_ptr<Tournament> &tournament, int matchCount)
{
    int roundsCount = 0;
    int matchesInRound = initialKnockoutMatchesCount(tournament, matchCount);
    while (matchesInRound >= 1) {
        ++roundsCount;
        if (matchesInRound == 1) {
            break;
        }
        matchesInRound /= 2;
    }
    return std::max(1, roundsCount);
}

bool isDoubleForfeitMatch(const std::shared_ptr<Match> &match)
{
    if (!match || !match->getResult().isPlayed()) {
        return false;
    }
    using enum MatchResult::Result;
    const auto &res = match->getResult();
    if (res.getResult() != Draw
        && res.getResult() != WhiteWin
        && res.getResult() != BlackWin) {
        return true;
    }
    return res.getWhiteScore() == 0.0 && res.getBlackScore() == 0.0;
}

bool isKnockoutPairResolved(const std::shared_ptr<Match> &match)
{
    if (!match || !match->getWhitePlayer() || !match->getBlackPlayer() || !match->getResult().isPlayed()) {
        return false;
    }
    if (isDoubleForfeitMatch(match)) {
        return true;
    }
    const bool wArch = match->getWhitePlayer()->isArchived();
    if (const bool bArch = match->getBlackPlayer()->isArchived(); wArch != bArch) {
        return true;
    }
    return match->getResult().getWhiteScore() != match->getResult().getBlackScore();
}

bool hasDecisiveKnockoutOutcome(const std::shared_ptr<Match> &match)
{
    if (!isKnockoutPairResolved(match) || isDoubleForfeitMatch(match)) {
        return false;
    }
    return true;
}

bool tryGetDecisiveOutcomeIds(const std::shared_ptr<Match> &match, std::pair<int, int> &outWinnerLoser)
{
    if (!hasDecisiveKnockoutOutcome(match)) {
        return false;
    }
    const auto wId = match->getWhitePlayer()->getId();
    const auto bId = match->getBlackPlayer()->getId();
    const bool wArch = match->getWhitePlayer()->isArchived();
    const bool bArch = match->getBlackPlayer()->isArchived();

    if (wArch && !bArch) {
        outWinnerLoser = {bId, wId};
        return true;
    }
    if (bArch && !wArch) {
        outWinnerLoser = {wId, bId};
        return true;
    }

    const auto ws = match->getResult().getWhiteScore();
    const auto bs = match->getResult().getBlackScore();
    if (ws > bs) {
        outWinnerLoser = {wId, bId};
        return true;
    }
    if (bs > ws) {
        outWinnerLoser = {bId, wId};
        return true;
    }
    return false;
}

QVector<std::pair<int, int>> stageDecisiveOutcomes(const QVector<std::shared_ptr<Match>> &stage)
{
    QVector<qint64> pairOrder;
    QMap<qint64, std::pair<int, int>> latestByPair;

    for (const auto &m : stage) {
        if (!m || !m->getWhitePlayer() || !m->getBlackPlayer() || !m->getResult().isPlayed()) {
            return {};
        }
        const qint64 key = unorderedPairKey(m->getWhitePlayer()->getId(), m->getBlackPlayer()->getId());
        if (!latestByPair.contains(key)) {
            pairOrder.push_back(key);
        }
        if (isDoubleForfeitMatch(m)) {
            latestByPair[key] = {-2, -2};
            continue;
        }
        std::pair<int, int> outcome{};
        if (tryGetDecisiveOutcomeIds(m, outcome)) {
            latestByPair[key] = outcome;
        } else if (!latestByPair.contains(key)) {
            latestByPair[key] = {-1, -1};
        }
    }

    QVector<std::pair<int, int>> result;
    result.reserve(pairOrder.size());
    for (const qint64 key : pairOrder) {
        const auto &outcome = latestByPair[key];
        if (outcome.first == -2 && outcome.second == -2) {
            continue;
        }
        if (outcome.first <= 0 || outcome.second <= 0) {
            return {};
        }
        result.push_back(outcome);
    }
    return result;
}

QVector<QPair<int, int>> replayDrawnStagePairs(const QVector<std::shared_ptr<Match>> &stage,
                                               const QMap<int, int> &colorBalance,
                                               int roundSalt)
{
    QVector<QPair<int, int>> replays;
    QSet<qint64> resolvedKeys;
    for (const auto &m : stage) {
        if (isKnockoutPairResolved(m)) {
            resolvedKeys.insert(unorderedPairKey(m->getWhitePlayer()->getId(), m->getBlackPlayer()->getId()));
        }
    }

    QSet<qint64> seenDrawKeys;
    for (const auto &m : stage) {
        if (!m || !m->getWhitePlayer() || !m->getBlackPlayer()) {
            continue;
        }
        const int wId = m->getWhitePlayer()->getId();
        const int bId = m->getBlackPlayer()->getId();
        const qint64 key = unorderedPairKey(wId, bId);
        if (resolvedKeys.contains(key)) {
            continue;
        }
        if (!isKnockoutPairResolved(m) && !seenDrawKeys.contains(key)) {
            seenDrawKeys.insert(key);
            replays.push_back(orientPairByBalance(wId, bId, colorBalance, roundSalt + static_cast<int>(replays.size())));
        }
    }
    return replays;
}

QVector<QVector<std::shared_ptr<Match>>> splitKnockoutStages(
    const std::shared_ptr<Tournament> &tournament,
    const QVector<std::shared_ptr<Match>> &validMatches)
{
    QVector<QVector<std::shared_ptr<Match>>> stages;
    if (validMatches.isEmpty()) {
        return stages;
    }

    const int totalRounds = totalKnockoutRoundsCount(
        tournament, static_cast<int>(validMatches.size()));
    const bool thirdPlaceEnabled = hasKnockoutThirdPlaceMatch(tournament);

    int roundIdx = 0;
    qsizetype idx = 0;
    while (idx < validMatches.size()) {
        const int baseRoundMatches = knockoutRoundMatchesForIndex(
            tournament, static_cast<int>(validMatches.size()), roundIdx);
        const bool isFinalRound = (baseRoundMatches == 1) || (roundIdx + 1 >= totalRounds);
        const int maxMatchesInStage = (isFinalRound && thirdPlaceEnabled) ? 2 : baseRoundMatches;

        QVector<std::shared_ptr<Match>> stage;
        QSet<qint64> resolvedPairsInStage;
        QSet<qint64> stagePairs;
        while (idx < validMatches.size()) {
            const auto &m = validMatches[idx];
            if (!m || !m->getWhitePlayer() || !m->getBlackPlayer()) {
                ++idx;
                stage.push_back(m);
                continue;
            }
            const qint64 pairKey = unorderedPairKey(m->getWhitePlayer()->getId(), m->getBlackPlayer()->getId());
            if (const bool isReplayOfCurrentStage = stagePairs.contains(pairKey);
                !isReplayOfCurrentStage && static_cast<int>(resolvedPairsInStage.size()) >= maxMatchesInStage) {
                break;
            }

            ++idx;
            stage.push_back(m);
            stagePairs.insert(pairKey);
            if (isKnockoutPairResolved(m)) {
                resolvedPairsInStage.insert(pairKey);
            }
        }
        stages.push_back(stage);
        ++roundIdx;
    }
    return stages;
}

QVector<QVector<std::shared_ptr<Match>>> splitRoundRobinCircles(
    const std::shared_ptr<Tournament> &tournament,
    const QVector<std::shared_ptr<Match>> &validMatches)
{
    QVector<QVector<std::shared_ptr<Match>>> stages;
    if (validMatches.isEmpty()) {
        return stages;
    }

    const auto participantCount = static_cast<int>(tournament ? tournament->getParticipants().size() : 0);
    const int basePlayers = std::max(participantCount, tournament ? tournament->getMaxPlayers() : 0);
    const int matchesPerCircle = std::max(1, (basePlayers * std::max(0, basePlayers - 1)) / 2);

    qsizetype idx = 0;
    while (idx < validMatches.size()) {
        const auto take = std::min(static_cast<qsizetype>(matchesPerCircle), validMatches.size() - idx);
        QVector<std::shared_ptr<Match>> circleStage;
        circleStage.reserve(take);
        for (qsizetype k = 0; k < take; ++k, ++idx) {
            circleStage.push_back(validMatches[idx]);
        }
        stages.push_back(std::move(circleStage));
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

QVector<int> stageWinners(const QVector<std::shared_ptr<Match>> &stage,
                          const QVector<std::shared_ptr<Player>> & /*seeded*/)
{
    const auto outcomes = stageDecisiveOutcomes(stage);
    if (outcomes.isEmpty()) {
        return {};
    }
    QVector<int> winners;
    winners.reserve(outcomes.size());
    for (const auto &[winnerId, loserId] : outcomes) {
        std::ignore = loserId;
        winners.push_back(winnerId);
    }
    return winners;
}

QVector<int> stageLosers(const QVector<std::shared_ptr<Match>> &stage,
                         const QVector<std::shared_ptr<Player>> & /*seeded*/)
{
    const auto outcomes = stageDecisiveOutcomes(stage);
    if (outcomes.isEmpty()) {
        return {};
    }
    QVector<int> losers;
    losers.reserve(outcomes.size());
    for (const auto &[winnerId, loserId] : outcomes) {
        std::ignore = winnerId;
        losers.push_back(loserId);
    }
    return losers;
}

QVector<QPair<int, int>> pairAdjacentPlayers(const QVector<int> &playersIds,
                                           const QSet<qint64> &existingUnordered)
{
    QVector<QPair<int, int>> pairs;
    for (const auto pairIdx : std::views::iota(qsizetype{0}, playersIds.size() / 2)) {
        const int a = playersIds[pairIdx * 2];
        const int b = playersIds[pairIdx * 2 + 1];
        if (a != b && !existingUnordered.contains(unorderedPairKey(a, b))) {
            pairs.push_back(qMakePair(a, b));
        }
    }
    return pairs;
}

QVector<QPair<int, int>> initialKnockoutPairs(const QVector<std::shared_ptr<Player>> &seeded,
                                              const QSet<qint64> &existingUnordered)
{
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

QSet<int> collectStagePlayerIds(const QVector<std::shared_ptr<Match>> &stage)
{
    QSet<int> ids;
    for (const auto &m : stage) {
        if (!m) {
            continue;
        }
        if (m->getWhitePlayer()) {
            ids.insert(m->getWhitePlayer()->getId());
        }
        if (m->getBlackPlayer()) {
            ids.insert(m->getBlackPlayer()->getId());
        }
    }
    return ids;
}

QVector<QPair<int, int>> incompleteKnockoutStagePairs(
    const QVector<std::shared_ptr<Match>> &lastStage,
    const QVector<std::shared_ptr<Player>> &seeded,
    const QVector<QVector<std::shared_ptr<Match>>> &stages,
    int lastIdx,
    const QSet<qint64> &existingUnordered)
{
    const QSet<int> usedIds = collectStagePlayerIds(lastStage);

    if (lastIdx > 0) {
        const QVector<int> winners = stageWinners(stages[lastIdx - 1], seeded);
        QVector<int> availWinners;
        for (int w : winners) {
            if (!usedIds.contains(w)) {
                availWinners.push_back(w);
            }
        }
        return pairAdjacentPlayers(availWinners, existingUnordered);
    }

    QVector<int> remaining;
    for (const auto &p : seeded) {
        if (p && !usedIds.contains(p->getId())) {
            remaining.push_back(p->getId());
        }
    }
    return pairAdjacentPlayers(remaining, existingUnordered);
}

QVector<QPair<int, int>> generateKnockoutPairs(const std::shared_ptr<Tournament> &tournament,
                                              const QVector<std::shared_ptr<Player>> &players,
                                              const QVector<std::shared_ptr<Match>> &validMatches,
                                              const QSet<qint64> &decidedPairs,
                                              const QMap<int, int> &colorBalance)
{
    QVector<std::shared_ptr<Player>> seeded = players;
    std::ranges::sort(seeded,
                      [](const std::shared_ptr<Player> &lhs, const std::shared_ptr<Player> &rhs) {
                          return lhs->getRatings().getClassical() > rhs->getRatings().getClassical();
                      });

    if (validMatches.isEmpty()) {
        return initialKnockoutPairs(seeded, decidedPairs);
    }

    const auto stages = tournament_draw::splitTournamentStages(tournament, validMatches);
    if (stages.isEmpty()) {
        return {};
    }

    const int lastIdx = static_cast<int>(stages.size()) - 1;
    const auto &lastStage = stages.last();

    if (QVector<QPair<int, int>> replays = replayDrawnStagePairs(lastStage, colorBalance, lastIdx);
        !replays.isEmpty()) {
        return replays;
    }

    const int baseMatchesInLast = knockoutRoundMatchesForIndex(
        tournament, static_cast<int>(validMatches.size()), lastIdx);
    const int totalRounds = totalKnockoutRoundsCount(
        tournament, static_cast<int>(validMatches.size()));
    const bool isFinalStage = (baseMatchesInLast == 1) || (lastIdx + 1 >= totalRounds);
    const bool thirdPlaceEnabled = hasKnockoutThirdPlaceMatch(tournament);

    if (isFinalStage && thirdPlaceEnabled && lastStage.size() == 1 && lastIdx > 0) {
        if (const QVector<int> losers = stageLosers(stages[lastIdx - 1], seeded); losers.size() == 2) {
            return pairAdjacentPlayers(losers, decidedPairs);
        }
        return {};
    }

    QSet<qint64> resolvedPairsInLast;
    QSet<qint64> distinctPairsInLast;
    for (const auto &m : lastStage) {
        if (m && m->getWhitePlayer() && m->getBlackPlayer()) {
            const qint64 key = unorderedPairKey(m->getWhitePlayer()->getId(), m->getBlackPlayer()->getId());
            distinctPairsInLast.insert(key);
            if (isKnockoutPairResolved(m)) {
                resolvedPairsInLast.insert(key);
            }
        }
    }

    if (static_cast<int>(distinctPairsInLast.size()) < baseMatchesInLast) {
        const auto missing = incompleteKnockoutStagePairs(lastStage, seeded, stages, lastIdx, decidedPairs);
        if (!missing.isEmpty()) {
            return missing;
        }
    }

    if (static_cast<int>(resolvedPairsInLast.size()) < static_cast<int>(distinctPairsInLast.size())) {
        return {};
    }

    if (isFinalStage) {
        return {};
    }

    const QVector<int> winners = stageWinners(lastStage, seeded);
    if (winners.size() < 2) {
        return {};
    }

    QVector<QPair<int, int>> pairs = pairAdjacentPlayers(winners, decidedPairs);
    if (const bool nextStageIsFinal = (winners.size() == 2);
        nextStageIsFinal && thirdPlaceEnabled && static_cast<int>(winners.size()) == 2) {
        if (const QVector<int> losers = stageLosers(lastStage, seeded); losers.size() == 2) {
            pairs.append(pairAdjacentPlayers(losers, decidedPairs));
        }
    }
    return pairs;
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
                                     bool avoidRematches,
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
        const auto bestIdx = selectSwissOpponent(ranked, idx, pairedIds, existingUnordered, avoidRematches);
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
    const auto cfg = resolveSwissConfig(tournament, static_cast<int>(players.size()));
    const int expectedPerRound = expectedSwissRoundMatches(static_cast<int>(players.size()));
    if (cfg.rounds <= 0 || expectedPerRound <= 0) {
        return {};
    }

    const auto stages = tournament_draw::splitTournamentStages(tournament, validMatches);
    if (!stages.isEmpty()) {
        const auto &lastStage = stages.last();
        const auto lastSize = static_cast<int>(lastStage.size());
        if (lastSize < expectedPerRound) {
            const QSet<int> busyInCurrentRound = collectStagePlayerIds(lastStage);
            const QVector<SwissEntry> remainingRanked = buildRankedSwissEntries(
                tournament, players, busyInCurrentRound);
            const int missingPairs = expectedPerRound - lastSize;
            const int currentRoundIdx = std::max(0, static_cast<int>(stages.size()) - 1);
            return pairSwissPool(remainingRanked, colorBalance, currentRoundIdx,
                                 existingUnordered, cfg.avoidRematches, missingPairs);
        }
    }

    const auto completedRounds = static_cast<int>(stages.size());
    if (completedRounds >= cfg.rounds) {
        return {};
    }

    const QVector<SwissEntry> ranked = buildRankedSwissEntries(tournament, players, {});
    return pairSwissPool(ranked, colorBalance, completedRounds,
                         existingUnordered, cfg.avoidRematches, expectedPerRound);
}

QVector<QPair<int, int>> generateRoundRobinPairs(const std::shared_ptr<Tournament> &tournament,
                                                const QVector<std::shared_ptr<Player>> &players,
                                                const QVector<std::shared_ptr<Match>> &validMatches)
{
    QVector<int> playerIds;
    playerIds.reserve(players.size());
    for (const auto &p : players) {
        if (p) {
            playerIds.push_back(p->getId());
        }
    }

    const auto cfg = resolveRoundRobinConfig(tournament);
    const auto blocks = buildRoundRobinBlocks(playerIds, cfg);
    qsizetype consumedMatches = validMatches.size();

    for (const auto &circleBlock : blocks) {
        const auto bSize = circleBlock.size();
        if (consumedMatches >= bSize) {
            consumedMatches -= bSize;
            continue;
        }
        QVector<QPair<int, int>> remainingInCircle;
        remainingInCircle.reserve(bSize - consumedMatches);
        for (qsizetype i = consumedMatches; i < bSize; ++i) {
            remainingInCircle.push_back(circleBlock[i]);
        }
        return remainingInCircle;
    }
    return {};
}

bool isFullKnockoutCompleted(const std::shared_ptr<Tournament> &tournament,
                             const QVector<std::shared_ptr<Match>> &validMatches)
{
    const auto stages = tournament_draw::splitTournamentStages(tournament, validMatches);
    if (stages.isEmpty()) {
        return false;
    }

    const int requiredRounds = totalKnockoutRoundsCount(
        tournament, static_cast<int>(validMatches.size()));
    const bool thirdPlaceEnabled = hasKnockoutThirdPlaceMatch(tournament);

    for (const auto &st : stages) {
        QSet<qint64> distinctPairs;
        QSet<qint64> resolvedPairs;
        for (const auto &m : st) {
            if (!m || !m->getWhitePlayer() || !m->getBlackPlayer()) {
                continue;
            }
            const qint64 key = unorderedPairKey(m->getWhitePlayer()->getId(), m->getBlackPlayer()->getId());
            distinctPairs.insert(key);
            if (isKnockoutPairResolved(m)) {
                resolvedPairs.insert(key);
            }
        }
        if (distinctPairs.isEmpty() || resolvedPairs.size() < distinctPairs.size()) {
            return false;
        }
    }

    const auto &lastStage = stages.last();
    const QVector<int> lastWinners = stageWinners(lastStage, {});
    const int lastIdx = static_cast<int>(stages.size()) - 1;
    const int baseMatchesInLast = knockoutRoundMatchesForIndex(
        tournament, static_cast<int>(validMatches.size()), lastIdx);

    if (const bool isFinalStage = (baseMatchesInLast == 1) || (lastIdx + 1 >= requiredRounds); isFinalStage) {
        if (thirdPlaceEnabled && lastIdx > 0) {
            const QVector<int> prevLosers = stageLosers(stages[lastIdx - 1], {});
            if (prevLosers.size() == 2 && lastStage.size() < 2) {
                return false;
            }
        }
        return true;
    }

    return lastWinners.size() < 2;
}

} // namespace

namespace tournament_draw {

QSet<int> &eloAppliedTournaments()
{
    static QSet<int> set;
    return set;
}

const QMap<int, TournamentEloEntry> &tournamentEloChanges(int tournamentId)
{
    static const QMap<int, TournamentEloEntry> emptyMap;
    const auto it = eloHistoryStore().constFind(tournamentId);
    return (it != eloHistoryStore().constEnd()) ? it.value() : emptyMap;
}

const QMap<int, QMap<int, TournamentEloEntry>> &allTournamentEloHistory()
{
    return eloHistoryStore();
}

void clearEloHistory()
{
    eloHistoryStore().clear();
    eloAppliedTournaments().clear();
}

void setTournamentEloEntry(int tournamentId, int playerId, const TournamentEloEntry &entry)
{
    if (tournamentId <= 0 || playerId <= 0) {
        return;
    }
    eloHistoryStore()[tournamentId][playerId] = entry;
    eloAppliedTournaments().insert(tournamentId);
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
    if (isRoundRobinTournament(tournament)) {
        return splitRoundRobinCircles(tournament, validMatches);
    }
    if (isSwissTournament(tournament)) {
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

    if (roundRobin) {
        return generateRoundRobinPairs(tournament, players, validMatches);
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

    QSet<qint64> decidedKnockoutPairs;
    for (const auto &m : validMatches) {
        if (isKnockoutPairResolved(m)) {
            decidedKnockoutPairs.insert(
                unorderedPairKey(m->getWhitePlayer()->getId(), m->getBlackPlayer()->getId()));
        }
    }

    if (knockout) {
        return generateKnockoutPairs(tournament, players, validMatches, decidedKnockoutPairs, colorBalance);
    }
    return generateSwissPairs(tournament, players, validMatches, existingUnordered, colorBalance);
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
        const auto cfg = resolveSwissConfig(tournament, playerCount);
        const int expectedPerRound = expectedSwissRoundMatches(playerCount);
        const auto stages = splitTournamentStages(tournament, validMatches);
        int fullRounds = 0;
        for (const auto &st : stages) {
            if (static_cast<int>(st.size()) >= expectedPerRound && expectedPerRound > 0) {
                ++fullRounds;
            }
        }
        if (cfg.rounds > 0 && fullRounds >= cfg.rounds) {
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
    const auto k = Elo::kFactor(toUnderlying(tournament->getTimeControl()));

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

    QMap<int, TournamentEloEntry> tournamentChanges;
    for (const auto &p : players) {
        const auto pid = p->getId();
        const auto rSelf = initialRating.value(pid, 1200);
        const auto gp = gamesPlayed.value(pid, 0);
        if (gp <= 0) {
            tournamentChanges[pid] = TournamentEloEntry{rSelf, rSelf, 0};
            continue;
        }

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
        const Ratings updatedRatings = applyDeltaByDiscipline(p->getRatings(), disc, delta);
        p->setRatings(updatedRatings);
        const int afterRating = getRatingByDiscipline(updatedRatings, disc);
        tournamentChanges[pid] = TournamentEloEntry{rSelf, afterRating, afterRating - rSelf};
    }

    eloHistoryStore().insert(tid, tournamentChanges);
    eloAppliedTournaments().insert(tid);
}

}
