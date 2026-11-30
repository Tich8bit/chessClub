#include "trainingSession.h"
#include <algorithm>
#include "player.h"

TrainingSession::TrainingSession(int id, std::string_view title, std::string_view topic, int durationMinutes, std::shared_ptr<Coach> coach)
    : Event(id, title), _topic(topic), _durationMinutes(durationMinutes), _coach(coach) {}

std::string_view TrainingSession::getTopic() const { return _topic; }
int TrainingSession::getDurationMinutes() const { return _durationMinutes; }
std::shared_ptr<Coach> TrainingSession::getCoach() const { return _coach; }
const Collection<Member>& TrainingSession::getParticipants() const { return _participants; }

std::string TrainingSession::getType() const { return "Тренировка"; }
double TrainingSession::calculateMetric() const { return _durationMinutes; }
std::string TrainingSession::getMetricName() const { return "Нагрузка"; }

void TrainingSession::printInfo(std::ostream& os) const {
    Event::printInfo(os);
    os << "\n  Тема: " << _topic << "\n  Участников: " << _participants.size() << "\n";
}

TrainingSession& TrainingSession::operator+=(std::shared_ptr<Member> player) {
    _participants.add(player);
    return *this;
}

int TrainingSession::completeTraining(int baseBoost) {
    if (!_coach) {
        return 0;
    }

    const auto& specs = _coach->getSpecializations();
    if (specs.empty()) {
        return 0;
    }

    const int bonus = std::max(1, baseBoost + (_durationMinutes / 60) * 2);
    int updatedPlayers = 0;

    for (const auto& member : _participants) {
        if (auto player = std::dynamic_pointer_cast<Player>(member)) {
            player->applyTrainingBonus(specs, bonus);
            ++updatedPlayers;
        }
    }

    return bonus * updatedPlayers;
}