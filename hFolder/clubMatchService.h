#pragma once

#include <ctime>
#include <memory>
#include <string>

#include "matchResult.h"
#include "tournament.h"

class chessClub;
class DateTime;
class Match;
class Player;

class clubMatchService {
public:
    explicit clubMatchService(chessClub& club);

    std::string findTimeConflict(int playerId, std::time_t startTime, std::time_t endTime,
                               bool ignoreMatch = false, int ignoreMatchId = -1) const;
    std::string findMatchConflict(int whiteId, int blackId, const DateTime& date,
                                  Tournament::TimeControl control, int ignoreMatchId = -1) const;

    void createMatch(int id, std::shared_ptr<Player> white, std::shared_ptr<Player> black, const DateTime& date) const;
    bool createMatchInTournament(int matchId, int tournamentId, int whiteId, int blackId, const DateTime& date) const;
    bool createKnockoutMatchWithForfeitIfArchived(int matchId, int tournamentId,
                                                  int whiteId, int blackId,
                                                  const DateTime& date) const;

    bool setMatchResult(int matchId, MatchResult::Result result, int kOverride = 0) const;
    bool forfeitMatch(int matchId, int absentPlayerId) const;

    void applyElo(const Match& match, int kOverride = 0) const;
    void applyGameResult(Match& match) const;

    bool playMove(int matchId, const std::string& uci) const;
    bool resignMatch(int matchId, bool whiteSide) const;
    bool agreeDraw(int matchId) const;
    bool flagMatchByTimeout(int matchId, bool whiteTimedOut) const;
    bool undoMove(int matchId) const;

private:
    chessClub& _club;
};