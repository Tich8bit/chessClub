#pragma once

#include <ctime>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "collection.h"
#include "match.h"
#include "player.h"
#include "tournament.h"

enum class SortKey { ById, ByName, ByRating, ByScore };

class ChessClub {
public:
    explicit ChessClub(std::string_view name);

    std::string_view getName() const;
    size_t getPlayerCount() const;
    size_t getEventCount() const;
    size_t getMatchCount() const;

    const Collection<Player>& getPlayers() const;
    const Collection<Tournament>& getEvents() const;
    const Collection<Match>& getMatches() const;

    int nextPlayerId() const;
    int nextEventId() const;
    int nextMatchId() const;

    void addPlayer(std::shared_ptr<Player> player);
    void addEvent(std::shared_ptr<Tournament> tournament);
    void addMatch(std::shared_ptr<Match> match);

    std::shared_ptr<Player> findPlayerById(int id) const;
    std::shared_ptr<Tournament> findEventById(int id) const;
    std::shared_ptr<Match> findMatchById(int id) const;
    std::shared_ptr<Tournament> findTournamentById(int id) const;

    bool removePlayer(int id);
    bool removeEvent(int id);
    bool removeMatch(int id);

    bool archivePlayer(int id) const;
    bool unarchivePlayer(int id) const;
    bool archiveEvent(int id) const;
    bool unarchiveEvent(int id) const;
    bool archiveMatch(int id) const;
    bool unarchiveMatch(int id) const;

    bool enrollPlayer(int tournamentId, int playerId) const;
    bool withdrawPlayer(int tournamentId, int playerId);

    void createMatch(int id, std::shared_ptr<Player> white, std::shared_ptr<Player> black, const DateTime& date);

    bool createMatchInTournament(int matchId, int tournamentId, int whiteId, int blackId, const DateTime& date);

    bool setMatchResult(int matchId, MatchResult::Result result, int kOverride = 0) const;

    bool playMove(int matchId, const std::string& uci) const;
    bool resignMatch(int matchId, bool whiteSide) const;
    bool agreeDraw(int matchId) const;
    bool flagMatchByTimeout(int matchId, bool whiteTimedOut) const;
    bool undoMove(int matchId) const;

    std::vector<std::shared_ptr<Player>> sortedPlayers(SortKey key, bool ascending = true) const;

    std::vector<std::shared_ptr<Match>> matchesOfPlayer(int playerId) const;

    void renumberIds() const;

    void recalculateStatistics() const;

    void printAllPlayers() const;
    void printAllEvents() const;
    void printAllMatches() const;

    ChessClub& operator+=(std::shared_ptr<Player> player);
    ChessClub& operator+=(std::shared_ptr<Tournament> tournament);
    ChessClub& operator+=(std::shared_ptr<Match> match);

private:
    std::string findTimeConflict(int playerId, std::time_t startTime, std::time_t endTime,
                                 bool ignoreMatch, int ignoreMatchId) const;
    std::string findMatchConflict(int whiteId, int blackId, const DateTime& date,
                                  Tournament::TimeControl control, int ignoreMatchId = -1) const;

    void applyElo(const Match& match, int kOverride = 0) const;
    void applyGameResult(Match& match) const;

    std::string _clubName;
    Collection<Player> _players;
    Collection<Tournament> _events;
    Collection<Match> _matches;
};