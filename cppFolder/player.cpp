#include "player.h"

#include "exceptions/exception.h"

Player::Player(int id, std::string_view firstName, std::string_view lastName, std::string_view middleName,
               const Ratings& ratings, int wins, int draws, int losses)
    : _id(id)
    , _firstName(firstName)
    , _lastName(lastName)
    , _middleName(middleName)
    , _ratings(ratings)
    , _wins(wins)
    , _draws(draws)
    , _losses(losses) {
    if (id <= 0) {
        throw InvalidDataException("ID > 0");
    }
    if (firstName.empty() || lastName.empty()) {
        throw InvalidDataException("имя/фамилия пустые");
    }
}

int Player::getId() const { return _id; }
std::string_view Player::getFirstName() const { return _firstName; }
std::string_view Player::getLastName() const { return _lastName; }
std::string_view Player::getMiddleName() const { return _middleName; }

std::string Player::getFullName() const {
    std::string res(_lastName);
    if (!_firstName.empty()) {
        res += " ";
        res += _firstName;
    }
    if (!_middleName.empty()) {
        res += " ";
        res += _middleName;
    }
    return res;
}

std::string Player::getRole() const { return "Игрок"; }

const Ratings& Player::getRatings() const { return _ratings; }
int Player::getWins() const { return _wins; }
int Player::getDraws() const { return _draws; }
int Player::getLosses() const { return _losses; }
int Player::getGamesPlayed() const { return _wins + _draws + _losses; }

double Player::getScore() const {
    const int games = getGamesPlayed();
    if (games == 0) {
        return 0.0;
    }
    return (_wins + 0.5 * _draws) / games;
}

double Player::calculateMetric() const { return static_cast<double>(_ratings.getMax()); }
std::string Player::getMetricName() const { return "Максимальный рейтинг"; }

void Player::recordGame(double score) {
    if (score >= 1.0) {
        ++_wins;
    } else if (score > 0.0) {
        ++_draws;
    } else {
        ++_losses;
    }
}

void Player::setRatings(const Ratings& ratings) {
    _ratings = ratings;
}

void Player::resetStatistics() {
    _wins = 0;
    _draws = 0;
    _losses = 0;
}

bool Player::isArchived() const { return _archived; }
void Player::setArchived(bool archived) { _archived = archived; }

void Player::printInfo(std::ostream& os) const {
    os << "\n  Рейтинги: " << _ratings
       << "\n  В/Н/П: " << _wins << "/" << _draws << "/" << _losses
       << "\n  Очки: " << getScore();
}

std::ostream& operator<<(std::ostream& os, const Player& p) {
    os << "[" << p.getRole() << "] " << p.getFullName()
       << " | ID: " << p._id
       << " | Метрика: " << p.calculateMetric();
    p.printInfo(os);
    return os;
}