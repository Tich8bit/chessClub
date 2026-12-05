#include "matchResult.h"

namespace {
MatchResult::Reason sanitizeReason(MatchResult::Result result, MatchResult::Reason reason) {
    using Result = MatchResult::Result;
    using Reason = MatchResult::Reason;

    if (result == Result::NotPlayed) {
        return Reason::None;
    }

    switch (reason) {
    case Reason::None:
    case Reason::Checkmate:
    case Reason::Resignation:
    case Reason::Timeout:
    case Reason::DrawAgreement:
    case Reason::Stalemate:
    case Reason::Manual:
    case Reason::InsufficientMaterial:
        return reason;
    default:
        return Reason::None;
    }
}
}

MatchResult::MatchResult()
    : _result(Result::NotPlayed), _reason(Reason::None) {}

MatchResult::MatchResult(Result result, Reason reason)
    : _result(result), _reason(sanitizeReason(result, reason)) {}

MatchResult::Result MatchResult::getResult() const { return _result; }

MatchResult::Reason MatchResult::getReason() const { return _reason; }

void MatchResult::setResult(Result newResult, Reason newReason) {
    _result = newResult;
    _reason = sanitizeReason(_result, newReason);
}

void MatchResult::setReason(Reason newReason) {
    _reason = sanitizeReason(_result, newReason);
}

bool MatchResult::isPlayed() const { return _result != Result::NotPlayed; }

double MatchResult::getWhiteScore() const {
    if (_result == Result::WhiteWin) return 1.0;
    if (_result == Result::Draw) return 0.5;
    return 0.0;
}

double MatchResult::getBlackScore() const {
    if (_result == Result::BlackWin) return 1.0;
    if (_result == Result::Draw) return 0.5;
    return 0.0;
}

std::string MatchResult::reasonToString() const {
    using enum MatchResult::Reason;
    switch (_reason) {
    case None:               return "";
    case Checkmate:          return "мат";
    case Resignation:        return "сдача";
    case Timeout:            return "время";
    case DrawAgreement:      return "по соглашению";
    case Stalemate:          return "пат";
    case Manual:             return "вручную";
    case InsufficientMaterial: return "недостаток материала";
    }
    return "";
}

std::string MatchResult::toString() const {
    using enum MatchResult::Result;
    switch (_result) {
    case NotPlayed: return "не сыграна";
    case Draw:      return "ничья";
    case WhiteWin:  return "победа белых";
    case BlackWin:  return "победа чёрных";
    }
    return "";
}

std::string MatchResult::toDetailedString() const {
    const std::string base = toString();
    const std::string reasonStr = reasonToString();
    if (reasonStr.empty()) {
        return base;
    }
    return base + " (" + reasonStr + ")";
}

std::ostream& operator<<(std::ostream& os, const MatchResult& res) {
    os << res.toDetailedString();
    return os;
}