#include "player.h"

#include "exceptions/exception.h"

Player::Player(int id, const PlayerName& name, const Ratings& ratings, const MatchRecord& record)
    : _id(id)
    , _name(name)
    , _ratings(ratings)
    , _record(record) {
    if (id <= 0) {
        throw InvalidDataException("ID > 0");
    }
    if (_name.first.empty() || _name.last.empty()) {
        throw InvalidDataException("имя/фамилия пустые");
    }
}

int Player::getId() const { return _id; }
std::string_view Player::getFirstName() const { return _name.first; }
std::string_view Player::getLastName() const { return _name.last; }
std::string_view Player::getMiddleName() const { return _name.middle; }

std::string Player::getFullName() const {
    std::string res(_name.last);
    if (!_name.first.empty()) {
        res += " ";
        res += _name.first;
    }
    if (!_name.middle.empty()) {
        res += " ";
        res += _name.middle;
    }
    return res;
}

std::string Player::getRole() const { return "Игрок"; }

void Player::setName(const PlayerName& name) {
    if (name.first.empty() || name.last.empty()) {
        throw InvalidDataException("имя/фамилия пустые");
    }
    _name = name;
}

const Ratings& Player::getRatings() const { return _ratings; }
int Player::getWins() const { return _record.wins; }
int Player::getDraws() const { return _record.draws; }
int Player::getLosses() const { return _record.losses; }
int Player::getGamesPlayed() const { return _record.wins + _record.draws + _record.losses; }

double Player::getScore() const {
    const int games = getGamesPlayed();
    if (games == 0) {
        return 0.0;
    }
    return (_record.wins + 0.5 * _record.draws) / games;
}

double Player::calculateMetric() const { return static_cast<double>(_ratings.getMax()); }
std::string Player::getMetricName() const { return "Максимальный рейтинг"; }

void Player::recordGame(double score) {
    if (score >= 1.0) {
        ++_record.wins;
    } else if (score > 0.0) {
        ++_record.draws;
    } else {
        ++_record.losses;
    }
}

void Player::setRatings(const Ratings& ratings) {
    _ratings = ratings;
}

void Player::resetStatistics() {
    _record.wins = 0;
    _record.draws = 0;
    _record.losses = 0;
}

bool Player::isArchived() const { return _archived; }
void Player::setArchived(bool archived) { _archived = archived; }

std::string_view Player::getStatusText() const {
    return _archived ? "В архиве" : "Активен";
}

void Player::printInfo(std::ostream& os) const {
    os << "\n  Рейтинги: " << _ratings
       << "\n  В/Н/П: " << _record.wins << "/" << _record.draws << "/" << _record.losses
       << "\n  Очки: " << getScore();
}
