#include "tournament.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <ranges>
#include <utility>

#include "exceptions/exception.h"

Tournament::Tournament(int id, std::string_view title, TimeControl timeControl,
                       std::shared_ptr<TournamentSystem> system, int maxPlayers)
    : _id(id)
    , _title(title)
    , _timeControl(timeControl)
    , _system(std::move(system))
    , _maxPlayers(maxPlayers) {
    if (id <= 0) {
        throw InvalidDataException("ID турнира > 0");
    }
    if (title.empty()) {
        throw InvalidDataException("название не пустое");
    }
    if (!_system) {
        throw InvalidDataException("система турнира не задана");
    }
    _system->validateRules(_maxPlayers);
}

int Tournament::getId() const { return _id; }
std::string_view Tournament::getTitle() const { return _title; }

void Tournament::setTitle(std::string_view title) {
    if (title.empty()) {
        throw InvalidDataException("название не пустое");
    }
    _title = std::string(title);
}

Tournament::TimeControl Tournament::getTimeControl() const { return _timeControl; }
int Tournament::getMaxPlayers() const { return _maxPlayers; }
const Collection<Player>& Tournament::getParticipants() const { return _participants; }
const Collection<Match>& Tournament::getMatches() const { return _matches; }
std::shared_ptr<TournamentSystem> Tournament::getSystem() const { return _system; }

bool Tournament::isArchived() const { return _archived; }
void Tournament::setArchived(bool archived) { _archived = archived; }

std::string Tournament::getType() const { return "Турнир"; }
double Tournament::calculateMetric() const { return _system->calculateOptimalRounds(_maxPlayers); }
std::string Tournament::getMetricName() const { return "Игровая нагрузка"; }

void Tournament::printInfo(std::ostream& os) const {
    os << "\n  ID: " << _id
       << "\n  Система: " << _system->getName()
       << "\n  Участников: " << _participants.size() << "/" << _maxPlayers
       << "\n  Матчей: " << _matches.size() << "\n";
}

Tournament& Tournament::operator+=(std::shared_ptr<Player> player) {
    if (_participants.size() >= static_cast<size_t>(_maxPlayers)) {
        throw LimitExceededException("заполнен");
    }
    _participants.add(player);
    return *this;
}

Tournament& Tournament::operator-=(std::shared_ptr<Player> player) {
    _participants.removeIf([&player](const std::shared_ptr<Player>& p) { return p == player; });
    return *this;
}

Tournament& Tournament::operator+=(std::shared_ptr<Match> match) {
    _matches.add(match);
    return *this;
}

bool Tournament::hasParticipant(int playerId) const {
    return _participants.find([playerId](const std::shared_ptr<Player>& p) {
        return p->getId() == playerId;
    }) != nullptr;
}

bool Tournament::removeParticipant(int playerId) {
    return _participants.removeIf([playerId](const std::shared_ptr<Player>& p) {
        return p->getId() == playerId;
    }) > 0;
}

bool Tournament::removeMatch(int matchId) {
    return _matches.removeIf([matchId](const std::shared_ptr<Match>& m) {
        return m->getId() == matchId;
    }) > 0;
}

size_t Tournament::removeMatchesOf(int playerId) {
    return _matches.removeIf([playerId](const std::shared_ptr<Match>& m) {
        return m->getWhitePlayer()->getId() == playerId
            || m->getBlackPlayer()->getId() == playerId;
    });
}

namespace {

double headToHeadScoreBetween(const Collection<Match>& matches,
                              const std::shared_ptr<Player>& first,
                              const std::shared_ptr<Player>& second) {
    if (!first || !second) {
        return 0.0;
    }
    double score = 0.0;
    for (const auto& m : matches) {
        if (!m || !m->getResult().isPlayed()) {
            continue;
        }
        const auto& w = m->getWhitePlayer();
        const auto& b = m->getBlackPlayer();
        if (!w || !b) {
            continue;
        }
        if (w->getId() == first->getId() && b->getId() == second->getId()) {
            score += m->getResult().getWhiteScore();
        } else if (w->getId() == second->getId() && b->getId() == first->getId()) {
            score += m->getResult().getBlackScore();
        }
    }
    return score;
}

int compareHeadToHead(const Collection<Match>& matches,
                        const std::shared_ptr<Player>& a,
                        const std::shared_ptr<Player>& b) {
    const double aScore = headToHeadScoreBetween(matches, a, b);
    const double bScore = headToHeadScoreBetween(matches, b, a);
    if (aScore > bScore + 1e-9) {
        return 1;
    }
    if (bScore > aScore + 1e-9) {
        return -1;
    }
    return 0;
}

} // namespace

std::vector<Standing> Tournament::getStandings(bool useHeadToHead) const {
    std::map<std::shared_ptr<Player>, Standing> table;
    for (const auto& p : _participants) {
        table[p] = {p, 0, 0, 0, 0.0};
    }

    using enum MatchResult::Result;
    for (const auto& m : _matches) {
        const auto res = m->getResult();
        if (!res.isPlayed()) {
            continue;
        }
        const auto& w = m->getWhitePlayer();
        const auto& b = m->getBlackPlayer();
        table[w].points += res.getWhiteScore();
        table[b].points += res.getBlackScore();
        if (res.getResult() == WhiteWin) {
            table[w].wins++;
            table[b].losses++;
        } else if (res.getResult() == BlackWin) {
            table[b].wins++;
            table[w].losses++;
        } else if (res.getResult() == Draw) {
            table[w].draws++;
            table[b].draws++;
        }
    }

    std::vector<Standing> standings;
    standings.reserve(table.size());
    for (const auto& [p, s] : table) {
        standings.push_back(s);
    }
    std::ranges::sort(standings, [this, useHeadToHead](const Standing& a, const Standing& b) {
        if (std::fabs(a.points - b.points) > 1e-9) {
            return a.points > b.points;
        }
        if (useHeadToHead) {
            const int h2h = compareHeadToHead(_matches, a.player, b.player);
            if (h2h != 0) {
                return h2h > 0;
            }
        }
        const int idA = a.player ? a.player->getId() : 0;
        const int idB = b.player ? b.player->getId() : 0;
        return idA < idB;
    });
    return standings;
}
