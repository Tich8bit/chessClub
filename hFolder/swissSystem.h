#pragma once

#include "tournamentSystem.h"

class SwissSystem : public TournamentSystem {
public:
    explicit SwissSystem(int roundsCount = 5, bool avoidRematches = true);
    std::string getName() const override;
    int getTypeId() const override;
    int calculateOptimalRounds(int maxPlayers) const override;
    void validateRules(int maxPlayers) const override;
    int roundsCount() const noexcept { return _roundsCount; }
    bool avoidRematches() const noexcept { return _avoidRematches; }

private:
    int _roundsCount;
    bool _avoidRematches;
};
