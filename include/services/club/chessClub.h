#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "clubMatchService.h"
#include "clubTournamentService.h"
#include "collection.h"
#include "match.h"
#include "player.h"
#include "tournament.h"

enum class SortKey { ById, ByName, ByRating, ByScore };

class chessClub {
public:
    explicit chessClub(std::string_view name);

    std::string_view getName() const;

    const Collection<Player>& getPlayers() const;
    const Collection<Tournament>& getEvents() const;
    const Collection<Match>& getMatches() const;

    clubMatchService& matchesService();
    const clubMatchService& matchesService() const;
    clubTournamentService& tournamentsService();
    const clubTournamentService& tournamentsService() const;

    int nextPlayerId() const;
    int nextEventId() const;
    int nextMatchId() const;

    void addPlayer(std::shared_ptr<Player> player);
    void addEvent(std::shared_ptr<Tournament> tournament);
    void addMatch(std::shared_ptr<Match> match);

    std::shared_ptr<Player> findPlayerById(int id) const;
    std::shared_ptr<Tournament> findEventById(int id) const;
    std::shared_ptr<Match> findMatchById(int id) const;

    bool removePlayer(int id);
    bool removeEvent(int id);
    bool removeMatch(int id);

    void renumberIds() const;
    void recalculateStatistics() const;

    chessClub& operator+=(std::shared_ptr<Player> player);
    chessClub& operator+=(std::shared_ptr<Tournament> tournament);
    chessClub& operator+=(std::shared_ptr<Match> match);

private:
    std::string _clubName;
    Collection<Player> _players;
    Collection<Tournament> _events;
    Collection<Match> _matches;
    clubMatchService _matchService;
    clubTournamentService _tournamentService;
};