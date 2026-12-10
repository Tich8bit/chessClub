#include "chessClub.h"

#include <algorithm>
#include <iostream>
#include <map>
#include <ranges>
#include <utility>

#include "player.h"

chessClub::chessClub(std::string_view name)
    : _clubName(name)
    , _matchService(*this)
    , _tournamentService(*this)
{
}

std::string_view chessClub::getName() const { return _clubName; }
size_t chessClub::getPlayerCount() const { return _players.size(); }
size_t chessClub::getEventCount() const { return _events.size(); }
size_t chessClub::getMatchCount() const { return _matches.size(); }

const Collection<Player>& chessClub::getPlayers() const { return _players; }
const Collection<Tournament>& chessClub::getEvents() const { return _events; }
const Collection<Match>& chessClub::getMatches() const { return _matches; }

int chessClub::nextPlayerId() const
{
    int id = 1;
    while (findPlayerById(id)) {
        ++id;
    }
    return id;
}

int chessClub::nextEventId() const
{
    int id = 1;
    while (findEventById(id)) {
        ++id;
    }
    return id;
}

int chessClub::nextMatchId() const
{
    int id = 1;
    while (findMatchById(id)) {
        ++id;
    }
    return id;
}

void chessClub::addPlayer(std::shared_ptr<Player> player) { _players.add(player); }
void chessClub::addEvent(std::shared_ptr<Tournament> tournament) { _events.add(tournament); }
void chessClub::addMatch(std::shared_ptr<Match> match) { _matches.add(match); }

std::shared_ptr<Player> chessClub::findPlayerById(int id) const
{
    return _players.find([id](const std::shared_ptr<Player>& player) {
        return player->getId() == id;
    });
}

std::shared_ptr<Tournament> chessClub::findEventById(int id) const
{
    return _events.find([id](const std::shared_ptr<Tournament>& event) {
        return event->getId() == id;
    });
}

std::shared_ptr<Match> chessClub::findMatchById(int id) const
{
    return _matches.find([id](const std::shared_ptr<Match>& match) {
        return match->getId() == id;
    });
}

std::shared_ptr<Tournament> chessClub::findTournamentById(int id) const
{
    return findEventById(id);
}

bool chessClub::removePlayer(int id)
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

bool chessClub::removeEvent(int id)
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

bool chessClub::removeMatch(int id)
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

bool chessClub::archivePlayer(int id) const
{
    auto player = findPlayerById(id);
    if (!player) {
        return false;
    }
    player->setArchived(true);
    return true;
}

bool chessClub::unarchivePlayer(int id) const
{
    auto player = findPlayerById(id);
    if (!player) {
        return false;
    }
    player->setArchived(false);
    return true;
}

bool chessClub::archiveEvent(int id) const
{
    auto event = findEventById(id);
    if (!event) {
        return false;
    }
    event->setArchived(true);
    return true;
}

bool chessClub::unarchiveEvent(int id) const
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

bool chessClub::archiveMatch(int id) const
{
    auto match = findMatchById(id);
    if (!match) {
        return false;
    }
    match->setArchived(true);
    return true;
}

bool chessClub::unarchiveMatch(int id) const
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

bool chessClub::enrollPlayer(int tournamentId, int playerId) const
{
    return _tournamentService.enrollPlayer(tournamentId, playerId);
}

bool chessClub::withdrawPlayer(int tournamentId, int playerId) const
{
    return _tournamentService.withdrawPlayer(tournamentId, playerId);
}

void chessClub::createMatch(int id, std::shared_ptr<Player> white, std::shared_ptr<Player> black, const DateTime& date) const
{
    _matchService.createMatch(id, std::move(white), std::move(black), date);
}

bool chessClub::createMatchInTournament(int matchId, int tournamentId, int whiteId, int blackId, const DateTime& date) const
{
    return _matchService.createMatchInTournament(matchId, tournamentId, whiteId, blackId, date);
}

bool chessClub::setMatchResult(int matchId, MatchResult::Result result, int kOverride) const
{
    return _matchService.setMatchResult(matchId, result, kOverride);
}

bool chessClub::playMove(int matchId, const std::string& uci) const
{
    return _matchService.playMove(matchId, uci);
}

bool chessClub::resignMatch(int matchId, bool whiteSide) const
{
    return _matchService.resignMatch(matchId, whiteSide);
}

bool chessClub::agreeDraw(int matchId) const
{
    return _matchService.agreeDraw(matchId);
}

bool chessClub::flagMatchByTimeout(int matchId, bool whiteTimedOut) const
{
    return _matchService.flagMatchByTimeout(matchId, whiteTimedOut);
}

bool chessClub::undoMove(int matchId) const
{
    return _matchService.undoMove(matchId);
}

void chessClub::recalculateStatistics() const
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

std::vector<std::shared_ptr<Player>> chessClub::sortedPlayers(SortKey key, bool ascending) const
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

std::vector<std::shared_ptr<Match>> chessClub::matchesOfPlayer(int playerId) const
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

void chessClub::renumberIds() const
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

void chessClub::printAllPlayers() const
{
    std::cout << "\nИгроки:\n";
    _players.print();
}

void chessClub::printAllEvents() const
{
    std::cout << "\nТурниры:\n";
    _events.print();
}

void chessClub::printAllMatches() const
{
    std::cout << "\nМатчи:\n";
    _matches.print();
}

chessClub& chessClub::operator+=(std::shared_ptr<Player> player)
{
    addPlayer(std::move(player));
    return *this;
}

chessClub& chessClub::operator+=(std::shared_ptr<Tournament> tournament)
{
    addEvent(std::move(tournament));
    return *this;
}

chessClub& chessClub::operator+=(std::shared_ptr<Match> match)
{
    addMatch(std::move(match));
    return *this;
}