#pragma once

#include "tournamentSystem.h"

class KnockoutSystem : public TournamentSystem {
public:
    explicit KnockoutSystem(bool hasThirdPlaceMatch = false);
    std::string getName() const override;
    int getTypeId() const override;
    int calculateOptimalRounds(int maxPlayers) const override;
    void validateRules(int maxPlayers) const override;
    bool hasThirdPlaceMatch() const noexcept { return _hasThirdPlaceMatch; }

private:
    bool _hasThirdPlaceMatch;
};
