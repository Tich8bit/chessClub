#pragma once
#include <string>
#include <vector>
#include "member.h"

class Coach : public Member {
public:
    enum class Discipline {
        Classical = 0,
        Rapid = 1,
        Blitz = 2
    };

    Coach(int id, std::string_view firstName, std::string_view lastName, std::string_view middleName,
          const Ratings& ratings, int wins, int draws, int losses,
          int experienceYears, const std::vector<Discipline>& specializations);

    int getExperienceYears() const;
    const std::vector<Discipline>& getSpecializations() const;
    bool hasSpecialization(Discipline discipline) const;
    std::string specializationsToString() const;

    std::string getRole() const override;
    double calculateMetric() const override;
    std::string getMetricName() const override;
    void printInfo(std::ostream& os) const override;

    static std::string disciplineToString(Discipline discipline);

private:
    int _experienceYears;
    std::vector<Discipline> _specializations;
};