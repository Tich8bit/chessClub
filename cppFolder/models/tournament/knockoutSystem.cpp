#include "knockoutSystem.h"

#include "exceptions/exception.h"

KnockoutSystem::KnockoutSystem(bool hasThirdPlaceMatch)
    : _hasThirdPlaceMatch(hasThirdPlaceMatch)
{
}

std::string KnockoutSystem::getName() const { return "На выбывание"; }
int KnockoutSystem::getTypeId() const { return 2; }
int KnockoutSystem::calculateOptimalRounds(int maxPlayers) const
{
    int r = 0;
    int t = maxPlayers;
    while (t > 1) {
        t /= 2;
        ++r;
    }
    return r;
}

void KnockoutSystem::validateRules(int maxPlayers) const
{
    if ((maxPlayers & (maxPlayers - 1)) != 0) {
        throw InvalidDataException("нужно 2, 4, 8, 16...");
    }
}
