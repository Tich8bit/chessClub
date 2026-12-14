#pragma once

#include <memory>
#include <string>

class TournamentSystem {
public:
    virtual ~TournamentSystem() = default;
    virtual std::string getName() const = 0;
    virtual int getTypeId() const = 0;
    virtual int calculateOptimalRounds(int maxPlayers) const = 0;
    virtual void validateRules(int maxPlayers) const = 0;
    static std::shared_ptr<TournamentSystem> createFromId(int id);
};
