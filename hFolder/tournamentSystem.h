#pragma once
#include <string>
#include <memory>

class TournamentSystem {
public:
    virtual ~TournamentSystem() = default;
    virtual std::string getName() const = 0;
    virtual int getTypeId() const = 0;
    virtual int calculateOptimalRounds(int maxPlayers) const = 0;
    virtual void validateRules(int maxPlayers) const = 0;
    static std::shared_ptr<TournamentSystem> createFromId(int id);
};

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