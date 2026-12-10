#include "chessClub.h"

#include <algorithm>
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

const Collection<Player>& chessClub::getPlayers() const { return _players; }
const Collection<Tournament>& chessClub::getEvents() const { return _events; }
const Collection<Match>& chessClub::getMatches() const { return _matches; }

clubMatchService& chessClub::matchesService() { return _matchService; }
const clubMatchService& chessClub::matchesService() const { return _matchService; }
clubTournamentService& chessClub::tournamentsService() { return _tournamentService; }
const clubTournamentService& chessClub::tournamentsService() const { return _tournamentService; }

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