#include "player.h"

Player::Player(int id, std::string_view firstName, std::string_view lastName, std::string_view middleName,
               const Ratings& ratings, int wins, int draws, int losses)
    : Member(id, firstName, lastName, middleName, ratings, wins, draws, losses) {}

std::string Player::getRole() const { return "Игрок"; }
double Player::calculateMetric() const { return static_cast<double>(_ratings.getMax()); }
std::string Player::getMetricName() const { return "Максимальный рейтинг"; }

void Player::printInfo(std::ostream& os) const {
    os << "\n  Рейтинги: " << _ratings << "\n  В/Н/П: " << _wins << "/" << _draws << "/" << _losses << "\n  Очки: " << getScore();
}

void Player::applyTrainingBonus(const std::vector<Coach::Discipline>& disciplines, int boost) {
    int classical = _ratings.getClassical();
    int rapid = _ratings.getRapid();
    int blitz = _ratings.getBlitz();

    for (Coach::Discipline d : disciplines) {
        switch (d) {
        case Coach::Discipline::Classical: classical += boost; break;
        case Coach::Discipline::Rapid:     rapid += boost; break;
        case Coach::Discipline::Blitz:     blitz += boost; break;
        }
    }

    _ratings = Ratings(classical, rapid, blitz);
}