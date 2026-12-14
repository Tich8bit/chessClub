#pragma once

#include "tournamentSystem.h"

class RoundRobinSystem : public TournamentSystem {
public:
    explicit RoundRobinSystem(int circlesCount = 1, bool alternateColors = true);
    std::string getName() const override;
    int getTypeId() const override;
    int calculateOptimalRounds(int maxPlayers) const override;
    void validateRules(int maxPlayers) const override;
    int circlesCount() const noexcept { return _circlesCount; }
    bool alternateColors() const noexcept { return _alternateColors; }

private:
    int _circlesCount;
    bool _alternateColors;
};
