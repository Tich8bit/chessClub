#pragma once
#include <memory>
#include <ostream>
#include <string>
#include "matchResult.h"
#include "dateTime.h"
#include "player.h"

class ChessGame;

class chessClub;

class Match {
    friend class chessClub;
public:
    Match(int id, std::shared_ptr<Player> whitePlayer, std::shared_ptr<Player> blackPlayer, const DateTime& date);
    int getId() const;
    std::shared_ptr<Player> getWhitePlayer() const;
    std::shared_ptr<Player> getBlackPlayer() const;
    const DateTime& getDate() const;
    void setDate(const DateTime& date);
    MatchResult getResult() const;
    void setResult(MatchResult::Result newResult, MatchResult::Reason newReason = MatchResult::Reason::None);

    int getTournamentId() const;
    void setTournamentId(int tournamentId);

    bool isArchived() const;
    void setArchived(bool archived);

    bool hasGame() const;
    std::shared_ptr<ChessGame> game() const;
    void setGame(std::shared_ptr<ChessGame> game);

    friend std::ostream& operator<<(std::ostream& os, const Match& m) {
        os << "ID: " << m._id << " | " << m._date << " | " << m._whitePlayer->getFullName()
           << " vs " << m._blackPlayer->getFullName() << " | " << m._result;
        return os;
    }

private:
    int _id;
    std::shared_ptr<Player> _whitePlayer;
    std::shared_ptr<Player> _blackPlayer;
    DateTime _date;
    MatchResult _result{MatchResult::Result::NotPlayed, MatchResult::Reason::None};
    int _tournamentId = -1;
    bool _archived = false;
    std::shared_ptr<ChessGame> _game;
};
