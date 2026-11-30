#include "coach.h"
#include <algorithm>
#include "exceptions/exception.h"

Coach::Coach(int id, std::string_view firstName, std::string_view lastName, std::string_view middleName,
             const Ratings& ratings, int wins, int draws, int losses,
             int experienceYears, const std::vector<Discipline>& specializations)
    : Member(id, firstName, lastName, middleName, ratings, wins, draws, losses),
      _experienceYears(experienceYears) {
    if (experienceYears < 0 || experienceYears > 80) throw LimitExceededException("стаж 0-80");

    for (Discipline d : specializations) {
        if (std::find(_specializations.begin(), _specializations.end(), d) == _specializations.end()) {
            _specializations.push_back(d);
        }
    }
}

int Coach::getExperienceYears() const { return _experienceYears; }
const std::vector<Coach::Discipline>& Coach::getSpecializations() const { return _specializations; }

bool Coach::hasSpecialization(Discipline discipline) const {
    return std::find(_specializations.begin(), _specializations.end(), discipline) != _specializations.end();
}

std::string Coach::disciplineToString(Discipline discipline) {
    switch (discipline) {
    case Discipline::Classical: return "Классика";
    case Discipline::Rapid:     return "Рапид";
    case Discipline::Blitz:     return "Блиц";
    }
    return "Неизвестно";
}

std::string Coach::specializationsToString() const {
    if (_specializations.empty()) {
        return "Не указана";
    }
    std::string out;
    for (size_t i = 0; i < _specializations.size(); ++i) {
        if (i > 0) out += ", ";
        out += disciplineToString(_specializations[i]);
    }
    return out;
}

std::string Coach::getRole() const { return "Тренер"; }

double Coach::calculateMetric() const {
    return _experienceYears * 3.0 + static_cast<double>(_specializations.size()) * 10.0 + static_cast<double>(_ratings.getMax());
}

std::string Coach::getMetricName() const { return "Тренерский вклад"; }

void Coach::printInfo(std::ostream& os) const {
    os << "\n  Рейтинги: " << _ratings
       << "\n  Стаж: " << _experienceYears
       << "\n  Специализации: " << specializationsToString();
}