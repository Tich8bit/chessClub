#include "tournamentSystem.h"

#include "exceptions/exception.h"
#include "knockoutSystem.h"
#include "roundRobinSystem.h"
#include "swissSystem.h"

std::shared_ptr<TournamentSystem> TournamentSystem::createFromId(int id)
{
    if (id == 0) {
        return std::make_shared<RoundRobinSystem>();
    }
    if (id == 1) {
        return std::make_shared<SwissSystem>();
    }
    if (id == 2) {
        return std::make_shared<KnockoutSystem>();
    }
    throw InvalidDataException("Неизвестная система");
}
