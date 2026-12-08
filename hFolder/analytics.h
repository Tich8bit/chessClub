#pragma once

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "chessClub.h"
#include "player.h"

class ClubAnalytics {
public:
    static std::map<std::string, std::vector<std::shared_ptr<Player>>, std::less<>>
    groupPlayersByRole(const ChessClub& club);

    static std::set<std::string, std::less<>>
    getUniqueEventTitles(const ChessClub& club);

    static std::vector<std::shared_ptr<Player>>
    findTopNByMetric(const ChessClub& club, size_t n);

    static std::pair<std::shared_ptr<Player>, std::shared_ptr<Player>>
    findMinMaxMetric(const ChessClub& club);

    static size_t
    countPlayersWithRatingAbove(const ChessClub& club, int minRating);

    static std::vector<std::shared_ptr<Player>>
    filterPlayersByRole(const ChessClub& club, std::string_view role);

    static int
    sumRatings(const ChessClub& club);

    static std::vector<std::shared_ptr<Player>>
    sortByTwoCriteria(const ChessClub& club);
};