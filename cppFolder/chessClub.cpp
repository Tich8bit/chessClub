#include "chessClub.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <format>
#include <iostream>
#include <map>
#include <ranges>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include "chessgame.h"
#include "elo.h"
#include "exceptions/exception.h"
#include "player.h"

namespace {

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

template <typename EnumT>
constexpr auto toUnderlyingValue(EnumT value) noexcept
{
#if defined(__cpp_lib_to_underlying) && __cpp_lib_to_underlying >= 202102L
    return std::to_underlying(value);
#else
    return static_cast<std::underlying_type_t<EnumT>>(value);
#endif
}

}

ChessClub::ChessClub(std::string_view name)
    : _clubName(name)
{
}

std::string_view ChessClub::getName() const { return _clubName; }
size_t ChessClub::getPlayerCount() const { return _players.size(); }
size_t ChessClub::getEventCount() const { return _events.size(); }
size_t ChessClub::getMatchCount() const { return _matches.size(); }

const Collection<Player>& ChessClub::getPlayers() const { return _players; }
const Collection<Tournament>& ChessClub::getEvents() const { return _events; }
const Collection<Match>& ChessClub::getMatches() const { return _matches; }

int ChessClub::nextPlayerId() const
{
    int id = 1;
    while (findPlayerById(id)) {
        ++id;
    }
    return id;
}

int ChessClub::nextEventId() const
{
    int id = 1;
    while (findEventById(id)) {
        ++id;
    }
    return id;
}

int ChessClub::nextMatchId() const
{
    int id = 1;
    while (findMatchById(id)) {
        ++id;
    }
    return id;
}

void ChessClub::addPlayer(std::shared_ptr<Player> player) { _players.add(player); }
void ChessClub::addEvent(std::shared_ptr<Tournament> tournament) { _events.add(tournament); }
void ChessClub::addMatch(std::shared_ptr<Match> match) { _matches.add(match); }

std::shared_ptr<Player> ChessClub::findPlayerById(int id) const
{
    return _players.find([id](const std::shared_ptr<Player>& player) {
        return player->getId() == id;
    });
}

std::shared_ptr<Tournament> ChessClub::findEventById(int id) const
{
    return _events.find([id](const std::shared_ptr<Tournament>& event) {
        return event->getId() == id;
    });
}

std::shared_ptr<Match> ChessClub::findMatchById(int id) const
{
    return _matches.find([id](const std::shared_ptr<Match>& match) {
        return match->getId() == id;
    });
}

std::shared_ptr<Tournament> ChessClub::findTournamentById(int id) const
{
    return findEventById(id);
}

std::string ChessClub::findTimeConflict(int playerId, std::time_t startTime, std::time_t endTime,
                                        bool ignoreMatch, int ignoreMatchId) const
{
    if (playerId <= 0) {
        return {};
    }

    auto player = findPlayerById(playerId);
    const std::string playerLabel = player ? player->getFullName() : std::format("ID {}", playerId);

    for (const auto& match : _matches) {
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
            if (auto t = findTournamentById(match->getTournamentId())) {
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

std::string ChessClub::findMatchConflict(int whiteId, int blackId, const DateTime& date,
                                       Tournament::TimeControl control, int ignoreMatchId) const
{
    const std::time_t start = dateTimeToTimeT(date);
    const std::time_t end = start + static_cast<std::time_t>(matchDurationMinutes(control)) * 60;

    if (const std::string c1 = findTimeConflict(whiteId, start, end, true, ignoreMatchId); !c1.empty()) {
        return c1;
    }
    return findTimeConflict(blackId, start, end, true, ignoreMatchId);
}

bool ChessClub::removePlayer(int id)
{
    auto player = findPlayerById(id);
    if (!player) {
        return false;
    }

    bool hasHistory = false;
    for (const auto& match : _matches) {
        if ((match->getWhitePlayer() && match->getWhitePlayer()->getId() == id)
            || (match->getBlackPlayer() && match->getBlackPlayer()->getId() == id)) {
            hasHistory = true;
            break;
        }
    }

    if (!hasHistory) {
        for (const auto& tournament : _events) {
            if (tournament && tournament->hasParticipant(id)) {
                hasHistory = true;
                break;
            }
        }
    }

    if (hasHistory) {
        player->setArchived(true);
        return true;
    }

    _players.removeIf([id](const std::shared_ptr<Player>& item) {
        return item->getId() == id;
    });

    recalculateStatistics();
    return true;
}

bool ChessClub::removeEvent(int id)
{
    auto tournament = findEventById(id);
    if (!tournament) {
        return false;
    }

    bool hasPlayedMatches = false;
    std::vector<int> unplayedMatchIds;

    for (const auto& match : tournament->getMatches()) {
        if (!match) {
            continue;
        }
        if (match->getResult().isPlayed()) {
            hasPlayedMatches = true;
            match->setTournamentId(0);
            match->setArchived(true);
        } else {
            unplayedMatchIds.push_back(match->getId());
        }
    }

    for (int matchId : unplayedMatchIds) {
        removeMatch(matchId);
    }

    if (hasPlayedMatches || !tournament->getMatches().empty()) {
        tournament->setArchived(true);
        recalculateStatistics();
        return true;
    }

    _events.removeIf([id](const std::shared_ptr<Tournament>& item) {
        return item->getId() == id;
    });

    recalculateStatistics();
    return true;
}

bool ChessClub::removeMatch(int id)
{
    auto match = findMatchById(id);
    if (!match) {
        return false;
    }

    if (match->getResult().isPlayed()) {
        match->setArchived(true);
        return true;
    }

    _matches.removeIf([id](const std::shared_ptr<Match>& item) {
        return item->getId() == id;
    });

    for (const auto& tournament : _events) {
        if (tournament) {
            tournament->removeMatch(id);
        }
    }

    recalculateStatistics();
    return true;
}

bool ChessClub::archivePlayer(int id) const
{
    auto player = findPlayerById(id);
    if (!player) {
        return false;
    }
    player->setArchived(true);
    return true;
}

bool ChessClub::unarchivePlayer(int id) const
{
    auto player = findPlayerById(id);
    if (!player) {
        return false;
    }
    player->setArchived(false);
    return true;
}

bool ChessClub::archiveEvent(int id) const
{
    auto event = findEventById(id);
    if (!event) {
        return false;
    }
    event->setArchived(true);
    return true;
}

bool ChessClub::unarchiveEvent(int id) const
{
    auto event = findEventById(id);
    if (!event) {
        return false;
    }
    event->setArchived(false);

    for (const auto& match : event->getMatches()) {
        if (match && match->isArchived()) {
            match->setArchived(false);
        }
    }
    for (const auto& match : _matches) {
        if (match && match->getTournamentId() == id && match->isArchived()) {
            match->setArchived(false);
        }
    }

    recalculateStatistics();
    return true;
}

bool ChessClub::archiveMatch(int id) const
{
    auto match = findMatchById(id);
    if (!match) {
        return false;
    }
    match->setArchived(true);
    return true;
}

bool ChessClub::unarchiveMatch(int id) const
{
    auto match = findMatchById(id);
    if (!match) {
        return false;
    }
    match->setArchived(false);
    if (match->getTournamentId() > 0 && !findTournamentById(match->getTournamentId())) {
        match->setTournamentId(0);
    }
    recalculateStatistics();
    return true;
}

bool ChessClub::enrollPlayer(int tournamentId, int playerId) const
{
    auto tournament = findTournamentById(tournamentId);
    if (!tournament || tournament->isArchived()) {
        return false;
    }

    auto player = findPlayerById(playerId);
    if (!player || player->isArchived()) {
        return false;
    }

    if (tournament->hasParticipant(playerId)) {
        return false;
    }

    try {
        *tournament += player;
    } catch (const ChessException&) {
        return false;
    }

    return true;
}

bool ChessClub::withdrawPlayer(int tournamentId, int playerId)
{
    auto tournament = findTournamentById(tournamentId);
    if (!tournament) {
        return false;
    }

    std::vector<int> matchIds;
    for (const auto& match : tournament->getMatches()) {
        if (match->getWhitePlayer()->getId() == playerId
            || match->getBlackPlayer()->getId() == playerId) {
            if (!match->getResult().isPlayed()) {
                matchIds.push_back(match->getId());
            } else {
                match->setTournamentId(0);
                match->setArchived(true);
            }
        }
    }
    for (int matchId : matchIds) {
        removeMatch(matchId);
    }

    return tournament->removeParticipant(playerId);
}

void ChessClub::createMatch(int id, std::shared_ptr<Player> white, std::shared_ptr<Player> black, const DateTime& date)
{
    if (!white || !black || white->isArchived() || black->isArchived()) {
        throw InvalidDataException("нельзя создать партию с архивным игроком");
    }

    if (const std::string conflict = findMatchConflict(white->getId(), black->getId(), date, Tournament::TimeControl::Rapid); !conflict.empty()) {
        throw InvalidDataException(conflict);
    }

    _matches.add(std::make_shared<Match>(id, white, black, date));
}

bool ChessClub::createMatchInTournament(int matchId, int tournamentId, int whiteId, int blackId, const DateTime& date)
{
    auto tournament = findTournamentById(tournamentId);
    if (!tournament || tournament->isArchived()) {
        return false;
    }

    auto white = findPlayerById(whiteId);
    auto black = findPlayerById(blackId);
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
    _matches.add(match);
    *tournament += match;

    return true;
}

bool ChessClub::setMatchResult(int matchId, MatchResult::Result result, int kOverride) const
{
    auto match = findMatchById(matchId);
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

void ChessClub::applyElo(const Match& match, int kOverride) const
{
    int k = 20;
    Elo::Discipline discipline = Elo::Discipline::Classical;

    if (auto tournament = findTournamentById(match.getTournamentId())) {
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
        k = Elo::kFactor(static_cast<int>(toUnderlyingValue(tournament->getTimeControl())));
    }

    if (kOverride > 0) {
        k = kOverride;
    }

    Elo::applyMatch(match, k, discipline);
    recalculateStatistics();
}

void ChessClub::applyGameResult(Match& match) const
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

bool ChessClub::playMove(int matchId, const std::string& uci) const
{
    auto match = findMatchById(matchId);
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

bool ChessClub::resignMatch(int matchId, bool whiteSide) const
{
    auto match = findMatchById(matchId);
    if (!match || !match->hasGame() || match->getResult().isPlayed()) {
        return false;
    }

    match->game()->resign(whiteSide);
    applyGameResult(*match);
    return true;
}

bool ChessClub::agreeDraw(int matchId) const
{
    auto match = findMatchById(matchId);
    if (!match || !match->hasGame() || match->getResult().isPlayed()) {
        return false;
    }

    match->game()->agreeDraw();
    applyGameResult(*match);
    return true;
}

bool ChessClub::flagMatchByTimeout(int matchId, bool whiteTimedOut) const
{
    auto match = findMatchById(matchId);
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

bool ChessClub::undoMove(int matchId) const
{
    auto match = findMatchById(matchId);
    if (!match || !match->hasGame() || match->getResult().isPlayed()) {
        return false;
    }

    return match->game()->undoMove();
}

void ChessClub::recalculateStatistics() const
{
    for (const auto& player : _players) {
        player->resetStatistics();
    }

    for (const auto& match : _matches) {
        const auto result = match->getResult();
        if (!result.isPlayed()) {
            continue;
        }
        match->getWhitePlayer()->recordGame(result.getWhiteScore());
        match->getBlackPlayer()->recordGame(result.getBlackScore());
    }
}

std::vector<std::shared_ptr<Player>> ChessClub::sortedPlayers(SortKey key, bool ascending) const
{
    std::vector<std::shared_ptr<Player>> result(_players.begin(), _players.end());

    const auto comparator = [key](const std::shared_ptr<Player>& lhs,
                                  const std::shared_ptr<Player>& rhs) {
        using enum SortKey;
        switch (key) {
        case ById:     return lhs->getId() < rhs->getId();
        case ByName:   return lhs->getFullName() < rhs->getFullName();
        case ByRating: return lhs->calculateMetric() < rhs->calculateMetric();
        case ByScore:  return lhs->getScore() < rhs->getScore();
        }
        return false;
    };

    std::ranges::sort(result, comparator);
    if (!ascending) {
        std::ranges::reverse(result);
    }

    return result;
}

std::vector<std::shared_ptr<Match>> ChessClub::matchesOfPlayer(int playerId) const
{
    std::vector<std::shared_ptr<Match>> result;

    for (const auto& match : _matches) {
        if (match->getWhitePlayer()->getId() == playerId
            || match->getBlackPlayer()->getId() == playerId) {
            result.push_back(match);
        }
    }

    return result;
}

void ChessClub::renumberIds() const
{
    std::map<int, int> eventMap;

    std::vector<std::shared_ptr<Tournament>> events(_events.begin(), _events.end());
    std::ranges::sort(events,
                      [](const std::shared_ptr<Tournament>& a, const std::shared_ptr<Tournament>& b) {
                          return a->getId() < b->getId();
                      });

    int nextEvent = 1;
    for (const auto& event : events) {
        eventMap[event->getId()] = nextEvent;
        event->_id = nextEvent;
        ++nextEvent;
    }

    std::vector<std::shared_ptr<Player>> players(_players.begin(), _players.end());
    std::ranges::sort(players,
                      [](const std::shared_ptr<Player>& a, const std::shared_ptr<Player>& b) {
                          return a->getId() < b->getId();
                      });

    int nextPlayer = 1;
    for (const auto& player : players) {
        player->_id = nextPlayer;
        ++nextPlayer;
    }

    std::vector<std::shared_ptr<Match>> matches(_matches.begin(), _matches.end());
    std::ranges::sort(matches,
                      [](const std::shared_ptr<Match>& a, const std::shared_ptr<Match>& b) {
                          return a->getId() < b->getId();
                      });

    int nextMatch = 1;
    for (const auto& match : matches) {
        const int oldTournament = match->getTournamentId();
        match->_id = nextMatch;
        ++nextMatch;

        if (oldTournament > 0) {
            const auto it = eventMap.find(oldTournament);
            match->setTournamentId(it != eventMap.end() ? it->second : -1);
        }
    }
}

void ChessClub::printAllPlayers() const
{
    std::cout << "\nИгроки:\n";
    _players.print();
}

void ChessClub::printAllEvents() const
{
    std::cout << "\nТурниры:\n";
    _events.print();
}

void ChessClub::printAllMatches() const
{
    std::cout << "\nМатчи:\n";
    _matches.print();
}

ChessClub& ChessClub::operator+=(std::shared_ptr<Player> player)
{
    addPlayer(player);
    return *this;
}

ChessClub& ChessClub::operator+=(std::shared_ptr<Tournament> tournament)
{
    addEvent(tournament);
    return *this;
}

ChessClub& ChessClub::operator+=(std::shared_ptr<Match> match)
{
    addMatch(match);
    return *this;
}