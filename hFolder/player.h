#pragma once

#include <iostream>
#include <string>
#include <string_view>

#include "ratings.h"

class chessClub;

class Player {
    friend class chessClub;

public:
    Player(int id, std::string_view firstName, std::string_view lastName, std::string_view middleName,
           const Ratings& ratings, int wins = 0, int draws = 0, int losses = 0);

    int getId() const;
    std::string_view getFirstName() const;
    std::string_view getLastName() const;
    std::string_view getMiddleName() const;
    std::string getFullName() const;
    std::string getRole() const;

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

    void printInfo(std::ostream& os) const;
    friend std::ostream& operator<<(std::ostream& os, const Player& p);

private:
    int _id;
    std::string _firstName;
    std::string _lastName;
    std::string _middleName;
    Ratings _ratings;
    int _wins;
    int _draws;
    int _losses;
    bool _archived = false;
};