#include "tournament.h"

#include <algorithm>
#include <map>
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
    _participants.add(std::move(player));
    return *this;
}

Tournament& Tournament::operator-=(std::shared_ptr<Player> player) {
    _participants.removeIf([&player](const std::shared_ptr<Player>& p) { return p == player; });
    return *this;
}

Tournament& Tournament::operator+=(std::shared_ptr<Match> match) {
    _matches.add(std::move(match));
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

std::vector<Standing> Tournament::getStandings(bool useHeadToHead) const {
    (void)useHeadToHead;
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
    std::sort(standings.begin(), standings.end(),
              [](const Standing& a, const Standing& b) { return a.points > b.points; });
    return standings;
}

std::ostream& operator<<(std::ostream& os, const Tournament& t) {
    os << "[" << t.getType() << "] " << t._title << " | ID: " << t._id;
    t.printInfo(os);
    return os;
}