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
#include "match.h"
#include "player.h"

class ClubAnalytics {
public:
    static std::map<std::string, std::vector<std::shared_ptr<Player>>, std::less<>>
    groupPlayersByRole(const chessClub& club);

    static std::set<std::string, std::less<>>
    getUniqueEventTitles(const chessClub& club);

    static std::vector<std::shared_ptr<Player>>
    findTopNByMetric(const chessClub& club, size_t n);

    static std::pair<std::shared_ptr<Player>, std::shared_ptr<Player>>
    findMinMaxMetric(const chessClub& club);

    static size_t
    countPlayersWithRatingAbove(const chessClub& club, int minRating);

    static std::vector<std::shared_ptr<Player>>
    filterPlayersByRole(const chessClub& club, std::string_view role);

    static int
    sumRatings(const chessClub& club);

    static std::vector<std::shared_ptr<Player>>
    sortByTwoCriteria(const chessClub& club);

    static std::vector<std::shared_ptr<Player>>
    sortedPlayers(const chessClub& club, SortKey key, bool ascending = true);

    static std::vector<std::shared_ptr<Match>>
    matchesOfPlayer(const chessClub& club, int playerId);

    static bool archivePlayer(const chessClub& club, int id);
    static bool unarchivePlayer(const chessClub& club, int id);
    static bool archiveEvent(const chessClub& club, int id);
    static bool unarchiveEvent(const chessClub& club, int id);
    static bool archiveMatch(const chessClub& club, int id);
    static bool unarchiveMatch(const chessClub& club, int id);

    static void printAllPlayers(const chessClub& club);
    static void printAllEvents(const chessClub& club);
    static void printAllMatches(const chessClub& club);
};