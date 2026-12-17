#pragma once

#include <iostream>
#include <string>
#include <string_view>

#include "ratings.h"

class chessClub;

class Player {
    friend class chessClub;

public:
    struct PlayerName {
        std::string first;
        std::string last;
        std::string middle;
    };

    struct MatchRecord {
        int wins = 0;
        int draws = 0;
        int losses = 0;
    };

    Player(int id, const PlayerName& name, const Ratings& ratings, const MatchRecord& record);

    int getId() const;
    std::string_view getFirstName() const;
    std::string_view getLastName() const;
    std::string_view getMiddleName() const;
    std::string getFullName() const;
    std::string getRole() const;

    void setName(const PlayerName& name);

    const Ratings& getRatings() const;
    int getWins() const;
    int getDraws() const;
    int getLosses() const;
    int getGamesPlayed() const;
    double getScore() const;
    double calculateMetric() const;
    std::string getMetricName() const;

    void recordGame(double score);
    void setRatings(const Ratings& ratings);
    void resetStatistics();

    bool isArchived() const;
    void setArchived(bool archived);
    std::string_view getStatusText() const;

    void printInfo(std::ostream& os) const;

    friend std::ostream& operator<<(std::ostream& os, const Player& p) {
        os << "[" << p.getRole() << "] " << p.getFullName()
           << " | ID: " << p._id
           << " | Метрика: " << p.calculateMetric();
        p.printInfo(os);
        return os;
    }

private:
    int _id;
    PlayerName _name;
    Ratings _ratings;
    MatchRecord _record;
    bool _archived = false;
};
