#pragma once

#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "collection.h"
#include "match.h"
#include "player.h"
#include "tournamentSystem.h"

struct Standing {
    std::shared_ptr<Player> player;
    int wins;
    int draws;
    int losses;
    double points;
};

class chessClub;

class Tournament {
    friend class chessClub;

public:
    enum class TimeControl { Blitz, Rapid, Classic };

    Tournament(int id, std::string_view title, TimeControl timeControl,
               std::shared_ptr<TournamentSystem> system, int maxPlayers);

    int getId() const;
    std::string_view getTitle() const;
    void setTitle(std::string_view title);
    TimeControl getTimeControl() const;
    int getMaxPlayers() const;
    const Collection<Player>& getParticipants() const;
    const Collection<Match>& getMatches() const;
    std::shared_ptr<TournamentSystem> getSystem() const;

    bool isArchived() const;
    void setArchived(bool archived);

    std::string getType() const;
    double calculateMetric() const;
    std::string getMetricName() const;
    void printInfo(std::ostream& os) const;

    Tournament& operator+=(std::shared_ptr<Player> player);
    Tournament& operator-=(std::shared_ptr<Player> player);
    Tournament& operator+=(std::shared_ptr<Match> match);
    std::vector<Standing> getStandings(bool useHeadToHead) const;

    bool hasParticipant(int playerId) const;
    bool removeParticipant(int playerId);
    bool removeMatch(int matchId);
    size_t removeMatchesOf(int playerId);

    friend std::ostream& operator<<(std::ostream& os, const Tournament& t) {
        os << "[" << t.getType() << "] " << t._title << " | ID: " << t._id;
        t.printInfo(os);
        return os;
    }

private:
    int _id;
    std::string _title;
    bool _archived = false;
    TimeControl _timeControl;
    std::shared_ptr<TournamentSystem> _system;
    int _maxPlayers;
    Collection<Player> _participants;
    Collection<Match> _matches;
};
