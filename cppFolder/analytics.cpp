#include "analytics.h"

#include <algorithm>
#include <iostream>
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

std::vector<std::shared_ptr<Player>>
ClubAnalytics::sortedPlayers(const chessClub& club, SortKey key, bool ascending)
{
    const auto& playersCol = club.getPlayers();
    std::vector<std::shared_ptr<Player>> result(playersCol.begin(), playersCol.end());

    const auto comparator = [key](const std::shared_ptr<Player>& lhs,
                                  const std::shared_ptr<Player>& rhs) {
        using enum SortKey;
        switch (key) {
        case ById:     return lhs->getId() < rhs->getId();
        case ByName:   return lhs->getFullName() < rhs->getFullName();
        case ByRating: return lhs->calculateMetric() < rhs->calculateMetric();
        case ByScore:  return lhs->getScore() < rhs->getScore();
        }
        return false;
    };

    std::ranges::sort(result, comparator);
    if (!ascending) {
        std::ranges::reverse(result);
    }

    return result;
}

std::vector<std::shared_ptr<Match>>
ClubAnalytics::matchesOfPlayer(const chessClub& club, int playerId)
{
    std::vector<std::shared_ptr<Match>> result;

    for (const auto& match : club.getMatches()) {
        if (match && ((match->getWhitePlayer() && match->getWhitePlayer()->getId() == playerId)
            || (match->getBlackPlayer() && match->getBlackPlayer()->getId() == playerId))) {
            result.push_back(match);
        }
    }

    return result;
}

bool ClubAnalytics::archivePlayer(const chessClub& club, int id)
{
    auto player = club.findPlayerById(id);
    if (!player) {
        return false;
    }
    player->setArchived(true);
    return true;
}

bool ClubAnalytics::unarchivePlayer(const chessClub& club, int id)
{
    auto player = club.findPlayerById(id);
    if (!player) {
        return false;
    }
    player->setArchived(false);
    return true;
}

bool ClubAnalytics::archiveEvent(const chessClub& club, int id)
{
    auto event = club.findEventById(id);
    if (!event) {
        return false;
    }
    event->setArchived(true);
    return true;
}

bool ClubAnalytics::unarchiveEvent(const chessClub& club, int id)
{
    auto event = club.findEventById(id);
    if (!event) {
        return false;
    }
    event->setArchived(false);

    for (const auto& match : event->getMatches()) {
        if (match && match->isArchived()) {
            match->setArchived(false);
        }
    }
    for (const auto& match : club.getMatches()) {
        if (match && match->getTournamentId() == id && match->isArchived()) {
            match->setArchived(false);
        }
    }

    club.recalculateStatistics();
    return true;
}

bool ClubAnalytics::archiveMatch(const chessClub& club, int id)
{
    auto match = club.findMatchById(id);
    if (!match) {
        return false;
    }
    match->setArchived(true);
    return true;
}

bool ClubAnalytics::unarchiveMatch(const chessClub& club, int id)
{
    auto match = club.findMatchById(id);
    if (!match) {
        return false;
    }
    match->setArchived(false);
    if (match->getTournamentId() > 0 && !club.findEventById(match->getTournamentId())) {
        match->setTournamentId(0);
    }
    club.recalculateStatistics();
    return true;
}

void ClubAnalytics::printAllPlayers(const chessClub& club)
{
    std::cout << "\nИгроки:\n";
    club.getPlayers().print();
}

void ClubAnalytics::printAllEvents(const chessClub& club)
{
    std::cout << "\nТурниры:\n";
    club.getEvents().print();
}

void ClubAnalytics::printAllMatches(const chessClub& club)
{
    std::cout << "\nМатчи:\n";
    club.getMatches().print();
}