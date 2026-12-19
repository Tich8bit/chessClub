#include "clubMatchService.h"

#include <chrono>
#include <cstdio>
#include <format>
#include <type_traits>
#include <utility>

#include "chessClub.h"
#include "chessGame.h"
#include "elo.h"
#include "exceptions/exception.h"
#include "match.h"
#include "player.h"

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

std::time_t makeLocalTimeT(int year, int month, int day, int hour, int minute, int second)
{
    const std::chrono::year_month_day ymd{
        std::chrono::year{year},
        std::chrono::month{static_cast<unsigned>(month)},
        std::chrono::day{static_cast<unsigned>(day)}
    };
    const auto tp = std::chrono::sys_days{ymd}
        + std::chrono::hours{hour}
        + std::chrono::minutes{minute}
        + std::chrono::seconds{second};
    return std::chrono::system_clock::to_time_t(std::chrono::sys_seconds{tp});
}

std::time_t dateTimeToTimeT(const DateTime& dt)
{
    const std::string s = dt.toString();
    int day = 0;
    int month = 0;
    int year = 0;
    int hour = 0;
    int minute = 0;
    if (int second = 0; std::sscanf(s.c_str(), "%d.%d.%d %d:%d:%d", &day, &month, &year, &hour, &minute, &second) >= 5) {
        return makeLocalTimeT(year, month, day, hour, minute, second);
    }
    if (std::sscanf(s.c_str(), "%d.%d.%d", &day, &month, &year) == 3) {
        return makeLocalTimeT(year, month, day, 0, 0, 0);
    }
    return makeLocalTimeT(2026, 1, 1, 12, 0, 0);
}

int matchDurationMinutes(Tournament::TimeControl control)
{
    using enum Tournament::TimeControl;
    switch (control) {
    case Blitz:   return 15;
    case Rapid:   return 30;
    case Classic: return 90;
    }
    return 30;
}

bool intervalsOverlap(std::time_t aStart, std::time_t aEnd, std::time_t bStart, std::time_t bEnd)
{
    if (aEnd <= aStart || bEnd <= bStart) {
        return false;
    }
    return (aStart < bEnd) && (bStart < aEnd);
}

MatchResult::Reason toMatchReason(ChessGame::EndReason reason)
{
    using GameReason = ChessGame::EndReason;
    using MatchReason = MatchResult::Reason;

    switch (reason) {
    case GameReason::Checkmate:
        return MatchReason::Checkmate;
    case GameReason::Stalemate:
        return MatchReason::Stalemate;
    case GameReason::InsufficientMaterial:
        return MatchReason::InsufficientMaterial;
    case GameReason::Resignation:
        return MatchReason::Resignation;
    case GameReason::Agreement:
        return MatchReason::DrawAgreement;
    case GameReason::FiftyMoves:
    case GameReason::Repetition:
        return MatchReason::DrawAgreement;
    case GameReason::None:
    default:
        return MatchReason::None;
    }
}

} // namespace

clubMatchService::clubMatchService(chessClub& club)
    : _club(club)
{
}

std::string clubMatchService::findTimeConflict(int playerId, std::time_t startTime, std::time_t endTime,
                                               bool ignoreMatch, int ignoreMatchId) const
{
    if (playerId <= 0) {
        return {};
    }

    auto player = _club.findPlayerById(playerId);
    const std::string playerLabel = player ? player->getFullName() : std::format("ID {}", playerId);

    for (const auto& match : _club.getMatches()) {
        if (!match || match->isArchived() || match->getResult().isPlayed()) {
            continue;
        }
        if (ignoreMatch && match->getId() == ignoreMatchId) {
            continue;
        }

        if (const bool involved = (match->getWhitePlayer() && match->getWhitePlayer()->getId() == playerId)
            || (match->getBlackPlayer() && match->getBlackPlayer()->getId() == playerId); !involved) {
            continue;
        }

        Tournament::TimeControl ctrl = Tournament::TimeControl::Rapid;
        if (match->getTournamentId() > 0) {
            if (auto t = _club.findEventById(match->getTournamentId())) {
                ctrl = t->getTimeControl();
            }
        }

        const std::time_t mStart = dateTimeToTimeT(match->getDate());
        const std::time_t mEnd = mStart + static_cast<std::time_t>(matchDurationMinutes(ctrl)) * 60;
        if (intervalsOverlap(startTime, endTime, mStart, mEnd)) {
            return std::format("{} уже занят в партии #{} ({})",
                               playerLabel, match->getId(), match->getDate().toString());
        }
    }

    return {};
}

std::string clubMatchService::findMatchConflict(int whiteId, int blackId, const DateTime& date,
                                                Tournament::TimeControl control, int ignoreMatchId) const
{
    const std::time_t start = dateTimeToTimeT(date);
    const std::time_t end = start + static_cast<std::time_t>(matchDurationMinutes(control)) * 60;

    if (const std::string c1 = findTimeConflict(whiteId, start, end, true, ignoreMatchId); !c1.empty()) {
        return c1;
    }
    return findTimeConflict(blackId, start, end, true, ignoreMatchId);
}

void clubMatchService::createMatch(int id, std::shared_ptr<Player> white, std::shared_ptr<Player> black, const DateTime& date) const
{
    if (!white || !black || white->isArchived() || black->isArchived()) {
        throw InvalidDataException("нельзя создать партию с архивным игроком");
    }

    if (const std::string conflict = findMatchConflict(white->getId(), black->getId(), date, Tournament::TimeControl::Rapid); !conflict.empty()) {
        throw InvalidDataException(conflict);
    }

    _club.addMatch(std::make_shared<Match>(id, white, black, date));
}

bool clubMatchService::createMatchInTournament(int matchId, int tournamentId, int whiteId, int blackId, const DateTime& date) const
{
    auto tournament = _club.findEventById(tournamentId);
    if (!tournament || tournament->isArchived()) {
        return false;
    }

    if (static_cast<int>(tournament->getParticipants().size()) < tournament->getMaxPlayers()) {
        return false;
    }

    auto white = _club.findPlayerById(whiteId);
    auto black = _club.findPlayerById(blackId);
    if (!white || !black || whiteId == blackId || white->isArchived() || black->isArchived()) {
        return false;
    }

    if (!tournament->hasParticipant(whiteId) || !tournament->hasParticipant(blackId)) {
        return false;
    }

    if (!findMatchConflict(whiteId, blackId, date, tournament->getTimeControl()).empty()) {
        return false;
    }

    auto match = std::make_shared<Match>(matchId, white, black, date);
    match->setTournamentId(tournamentId);
    _club.addMatch(match);
    *tournament += match;

    return true;
}

bool clubMatchService::createKnockoutMatchWithForfeitIfArchived(
    int matchId, int tournamentId, int whiteId, int blackId, const DateTime& date) const
{
    auto tournament = _club.findEventById(tournamentId);
    if (!tournament || tournament->isArchived() || whiteId == blackId) {
        return false;
    }

    auto white = _club.findPlayerById(whiteId);
    auto black = _club.findPlayerById(blackId);
    if (!white || !black) {
        return false;
    }

    const bool whiteArchived = white->isArchived();
    const bool blackArchived = black->isArchived();

    if (!whiteArchived && !blackArchived) {
        return createMatchInTournament(matchId, tournamentId, whiteId, blackId, date);
    }

    auto match = std::make_shared<Match>(matchId, white, black, date);
    match->setTournamentId(tournamentId);

    if (whiteArchived && !blackArchived) {
        match->setResult(MatchResult::Result::BlackWin, MatchResult::Reason::Manual);
    } else if (blackArchived && !whiteArchived) {
        match->setResult(MatchResult::Result::WhiteWin, MatchResult::Reason::Manual);
    } else {
        match->setResult(MatchResult::Result::DoubleForfeit, MatchResult::Reason::Manual);
    }

    _club.addMatch(match);
    *tournament += match;
    applyElo(*match);
    return true;
}

bool clubMatchService::setMatchResult(int matchId, MatchResult::Result result, int kOverride) const
{
    auto match = _club.findMatchById(matchId);
    if (!match || match->getResult().isPlayed()) {
        return false;
    }

    if (match->hasGame()) {
        return false;
    }

    match->setResult(result, MatchResult::Reason::Manual);
    applyElo(*match, kOverride);

    return true;
}

bool clubMatchService::forfeitMatch(int matchId, int absentPlayerId) const
{
    auto match = _club.findMatchById(matchId);
    if (!match || match->getResult().isPlayed()) {
        return false;
    }

    auto white = match->getWhitePlayer();
    auto black = match->getBlackPlayer();
    if (!white || !black) {
        return false;
    }

    const int wId = white->getId();
    if (const int bId = black->getId(); absentPlayerId != wId && absentPlayerId != bId) {
        return false;
    }

    const auto outcome = (absentPlayerId == wId)
        ? MatchResult::Result::BlackWin
        : MatchResult::Result::WhiteWin;

    match->setResult(outcome, MatchResult::Reason::Manual);
    applyElo(*match);
    return true;
}

void clubMatchService::applyElo(const Match& match, int kOverride) const
{
    int k = 20;
    Elo::Discipline discipline = Elo::Discipline::Classical;

    if (auto tournament = _club.findEventById(match.getTournamentId())) {
        using enum Tournament::TimeControl;
        switch (tournament->getTimeControl()) {
        case Blitz:
            discipline = Elo::Discipline::Blitz;
            break;
        case Rapid:
            discipline = Elo::Discipline::Rapid;
            break;
        case Classic:
            discipline = Elo::Discipline::Classical;
            break;
        }
        k = Elo::kFactor(toUnderlying(tournament->getTimeControl()));
    }

    if (kOverride > 0) {
        k = kOverride;
    }

    Elo::applyMatch(match, k, discipline);
    _club.recalculateStatistics();
}

void clubMatchService::applyGameResult(Match& match) const
{
    auto game = match.game();
    if (!game || !game->isOver()) {
        return;
    }

    using enum MatchResult::Result;
    const MatchResult::Reason reason = toMatchReason(game->endReason());

    if (game->whiteWon()) {
        match.setResult(WhiteWin, reason);
    } else if (game->blackWon()) {
        match.setResult(BlackWin, reason);
    } else {
        match.setResult(Draw, reason);
    }

    applyElo(match);
}

bool clubMatchService::playMove(int matchId, const std::string& uci) const
{
    auto match = _club.findMatchById(matchId);
    if (!match || !match->hasGame() || match->getResult().isPlayed()) {
        return false;
    }

    if (!match->game()->makeMove(uci)) {
        return false;
    }

    if (match->game()->isOver()) {
        applyGameResult(*match);
    }

    return true;
}

bool clubMatchService::resignMatch(int matchId, bool whiteSide) const
{
    auto match = _club.findMatchById(matchId);
    if (!match || !match->hasGame() || match->getResult().isPlayed()) {
        return false;
    }

    match->game()->resign(whiteSide);
    applyGameResult(*match);
    return true;
}

bool clubMatchService::agreeDraw(int matchId) const
{
    auto match = _club.findMatchById(matchId);
    if (!match || !match->hasGame() || match->getResult().isPlayed()) {
        return false;
    }

    match->game()->agreeDraw();
    applyGameResult(*match);
    return true;
}

bool clubMatchService::flagMatchByTimeout(int matchId, bool whiteTimedOut) const
{
    auto match = _club.findMatchById(matchId);
    if (!match || !match->hasGame() || match->getResult().isPlayed()) {
        return false;
    }

    match->game()->resign(whiteTimedOut);
    const auto res = whiteTimedOut
        ? MatchResult::Result::BlackWin
        : MatchResult::Result::WhiteWin;
    match->setResult(res, MatchResult::Reason::Timeout);
    applyElo(*match);
    return true;
}

bool clubMatchService::undoMove(int matchId) const
{
    auto match = _club.findMatchById(matchId);
    if (!match || !match->hasGame() || match->getResult().isPlayed()) {
        return false;
    }

    return match->game()->undoMove();
}