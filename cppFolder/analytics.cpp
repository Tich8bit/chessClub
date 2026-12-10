#include "analytics.h"

#include <algorithm>
#include <numeric>
#include <ranges>
#include <string>
#include <string_view>

std::map<std::string, std::vector<std::shared_ptr<Player>>, std::less<>>
ClubAnalytics::groupPlayersByRole(const chessClub& club)
{
    std::map<std::string, std::vector<std::shared_ptr<Player>>, std::less<>> grouped;
    for (const auto& player : club.getPlayers()) {
        if (!player) {
            continue;
        }
        grouped[player->getRole()].push_back(player);
    }
    return grouped;
}

std::set<std::string, std::less<>>
ClubAnalytics::getUniqueEventTitles(const chessClub& club)
{
    std::set<std::string, std::less<>> titles;
    for (const auto& tournament : club.getEvents()) {
        if (!tournament) {
            continue;
        }
        titles.emplace(tournament->getTitle());
    }
    return titles;
}

std::vector<std::shared_ptr<Player>>
ClubAnalytics::findTopNByMetric(const chessClub& club, size_t n)
{
    std::vector<std::shared_ptr<Player>> players;
    for (const auto& player : club.getPlayers()) {
        if (player) {
            players.push_back(player);
        }
    }

    std::ranges::sort(players,
                      [](const std::shared_ptr<Player>& a, const std::shared_ptr<Player>& b) {
                          return a->calculateMetric() > b->calculateMetric();
                      });

    if (players.size() > n) {
        players.resize(n);
    }
    return players;
}

std::pair<std::shared_ptr<Player>, std::shared_ptr<Player>>
ClubAnalytics::findMinMaxMetric(const chessClub& club)
{
    std::shared_ptr<Player> minPlayer = nullptr;
    std::shared_ptr<Player> maxPlayer = nullptr;

    for (const auto& player : club.getPlayers()) {
        if (!player) {
            continue;
        }
        if (!minPlayer || player->calculateMetric() < minPlayer->calculateMetric()) {
            minPlayer = player;
        }
        if (!maxPlayer || player->calculateMetric() > maxPlayer->calculateMetric()) {
            maxPlayer = player;
        }
    }

    return {minPlayer, maxPlayer};
}

size_t
ClubAnalytics::countPlayersWithRatingAbove(const chessClub& club, int minRating)
{
    const auto& items = club.getPlayers().getItems();
    return static_cast<size_t>(std::ranges::count_if(
        items,
        [minRating](const std::shared_ptr<Player>& player) {
            return player && player->getRatings().getClassical() > minRating;
        }));
}

std::vector<std::shared_ptr<Player>>
ClubAnalytics::filterPlayersByRole(const chessClub& club, std::string_view role)
{
    std::vector<std::shared_ptr<Player>> result;
    for (const auto& player : club.getPlayers()) {
        if (player && player->getRole() == role) {
            result.push_back(player);
        }
    }
    return result;
}

int
ClubAnalytics::sumRatings(const chessClub& club)
{
    const auto& items = club.getPlayers().getItems();
    return std::accumulate(
        items.begin(), items.end(), 0,
        [](int acc, const std::shared_ptr<Player>& player) {
            return player ? acc + player->getRatings().getClassical() : acc;
        });
}

std::vector<std::shared_ptr<Player>>
ClubAnalytics::sortByTwoCriteria(const chessClub& club)
{
    std::vector<std::shared_ptr<Player>> players;
    for (const auto& player : club.getPlayers()) {
        if (player) {
            players.push_back(player);
        }
    }

    std::ranges::sort(players,
                      [](const std::shared_ptr<Player>& a, const std::shared_ptr<Player>& b) {
                          if (a->getScore() != b->getScore()) {
                              return a->getScore() > b->getScore();
                          }
                          return a->getFullName() < b->getFullName();
                      });

    return players;
}