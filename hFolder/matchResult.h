#pragma once
#include <iostream>
#include <string>

class MatchResult {
public:
    enum class Result { NotPlayed = -1, Draw = 0, WhiteWin = 1, BlackWin = 2, DoubleForfeit = 3 };
    enum class Reason {
        None = 0,
        Checkmate = 1,
        Resignation = 2,
        Timeout = 3,
        DrawAgreement = 4,
        Stalemate = 5,
        Manual = 6,
        InsufficientMaterial = 7
    };

    MatchResult();
    explicit MatchResult(Result result, Reason reason = Reason::None);

    Result getResult() const;
    Reason getReason() const;

    void setResult(Result newResult, Reason newReason = Reason::None);
    void setReason(Reason newReason);

    bool isPlayed() const;
    double getWhiteScore() const;
    double getBlackScore() const;

    std::string reasonToString() const;
    std::string toString() const;
    std::string toDetailedString() const;

    friend std::ostream& operator<<(std::ostream& os, const MatchResult& res) {
        os << res.toDetailedString();
        return os;
    }

private:
    Result _result;
    Reason _reason;
};