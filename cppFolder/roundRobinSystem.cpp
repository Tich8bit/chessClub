#include "roundRobinSystem.h"

#include "exceptions/exception.h"

RoundRobinSystem::RoundRobinSystem(int circlesCount, bool alternateColors)
    : _circlesCount(circlesCount)
    , _alternateColors(alternateColors)
{
}

std::string RoundRobinSystem::getName() const { return "Круговая"; }
int RoundRobinSystem::getTypeId() const { return 0; }
int RoundRobinSystem::calculateOptimalRounds(int maxPlayers) const
{
    return (maxPlayers > 1 ? maxPlayers - 1 : 1) * _circlesCount;
}

void RoundRobinSystem::validateRules(int maxPlayers) const
{
    if (maxPlayers < 3) {
        throw InvalidDataException("минимум 3 игрока");
    }
}
