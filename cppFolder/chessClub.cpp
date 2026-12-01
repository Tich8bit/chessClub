#include "chessClub.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <format>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "chessgame.h"
#include "elo.h"
#include "exceptions/exception.h"
#include "player.h"
#include "trainingSession.h"

namespace {

int parseIntView(std::string_view sv, bool& ok)
{
    int value = 0;
    const auto* begin = sv.data();
    const auto* end = begin + sv.size();
    const auto [ptr, ec] = std::from_chars(begin, end, value);
    if (ec != std::errc{} || ptr != end) {
        ok = false;
        return 0;
    }
    ok = true;
    return value;
}

std::time_t makeLocalTimeT(int year, int month, int day, int hour, int minute, int second)
{
    namespace chr = std::chrono;
    const auto ymd = chr::year{year} / month / day;
    if (!ymd.ok()) {
        return 0;
    }
    const auto localTp = chr::local_days{ymd}
        + chr::hours{hour}
        + chr::minutes{minute}
        + chr::seconds{second};
    try {
        const auto sysTp = chr::current_zone()->to_sys(localTp);
        return chr::system_clock::to_time_t(sysTp);
    } catch (...) {
        return 0;
    }
}

bool parseDatePart(std::string_view part, int& day, int& month, int& year)
{
    const auto d1 = part.find('.');
    if (d1 == std::string_view::npos) {
        return false;
    }
    const auto d2 = part.find('.', d1 + 1);
    if (d2 == std::string_view::npos) {
        return false;
    }
    bool ok1 = false;
    bool ok2 = false;
    bool ok3 = false;
    day = parseIntView(part.substr(0, d1), ok1);
    month = parseIntView(part.substr(d1 + 1, d2 - d1 - 1), ok2);
    year = parseIntView(part.substr(d2 + 1), ok3);
    return ok1 && ok2 && ok3;
}

bool parseTimePart(std::string_view part, int& hour, int& minute, int& second)
{
    hour = 0;
    minute = 0;
    second = 0;

    const auto c1 = part.find(':');
    if (c1 == std::string_view::npos) {
        return false;
    }
    const auto c2 = part.find(':', c1 + 1);
    bool okH = false;
    bool okM = false;
    bool okS = true;
    hour = parseIntView(part.substr(0, c1), okH);
    if (c2 == std::string_view::npos) {
        minute = parseIntView(part.substr(c1 + 1), okM);
    } else {
        minute = parseIntView(part.substr(c1 + 1, c2 - c1 - 1), okM);
        second = parseIntView(part.substr(c2 + 1), okS);
    }
    return okH && okM && okS;
}

std::time_t dateTimeToTimeT(const DateTime& dt)
{
    const std::string s = dt.toString();
    const std::string_view sv(s);
    const auto spacePos = sv.find(' ');

    int day = 0;
    int month = 0;
    int year = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;

    if (spacePos == std::string_view::npos) {
        if (parseDatePart(sv, day, month, year)) {
            return makeLocalTimeT(year, month, day, 0, 0, 0);
        }
        return makeLocalTimeT(2026, 1, 1, 12, 0, 0);
    }

    if (parseDatePart(sv.substr(0, spacePos), day, month, year)
        && parseTimePart(sv.substr(spacePos + 1), hour, minute, second)) {
        return makeLocalTimeT(year, month, day, hour, minute, second);
    }

    return makeLocalTimeT(2026, 1, 1, 12, 0, 0);
}

int matchDurationMinutes(Tournament::TimeControl control)
{
    switch (control) {
    case Tournament::TimeControl::Blitz:   return 15;
    case Tournament::TimeControl::Rapid:   return 30;
    case Tournament::TimeControl::Classic: return 90;
    }
    return 30;
}

bool parseTrainingStartTime(const TrainingSession& training, std::time_t& outStart)
{
    const std::string topic(training.getTopic());
    const auto openPos = topic.find('[');
    if (openPos == std::string::npos) {
        return false;
    }
    const auto closePos = topic.find(']', openPos + 1);
    if (closePos == std::string::npos) {
        return false;
    }

    const std::string inside = topic.substr(openPos + 1, closePos - openPos - 1);
    const std::string_view sv(inside);
    const auto spacePos = sv.find(' ');
    if (spacePos == std::string_view::npos) {
        return false;
    }

    int day = 0;
    int month = 0;
    int year = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    if (parseDatePart(sv.substr(0, spacePos), day, month, year)
        && parseTimePart(sv.substr(spacePos + 1), hour, minute, second)) {
        outStart = makeLocalTimeT(year, month, day, hour, minute, 0);
        return true;
    }
    return false;
}

bool intervalsOverlap(std::time_t aStart, std::time_t aEnd, std::time_t bStart, std::time_t bEnd)
{
    if (aEnd <= aStart || bEnd <= bStart) {
        return false;
    }
    return (aStart < bEnd) && (bStart < aEnd);
}

bool isMemberInTraining(const TrainingSession& tr, int memberId)
{
    if (tr.getCoach() && tr.getCoach()->getId() == memberId) {
        return true;
    }
    return std::any_of(tr.getParticipants().begin(), tr.getParticipants().end(),
                       [memberId](const auto& p) { return p && p->getId() == memberId; });
}

bool isMemberInMatch(const Match& match, int memberId)
{
    const bool inWhite = match.getWhitePlayer() && match.getWhitePlayer()->getId() == memberId;
    const bool inBlack = match.getBlackPlayer() && match.getBlackPlayer()->getId() == memberId;
    return inWhite || inBlack;
}

bool hasPlayerHistoryInCollection(const Collection<Match>& matches,
                                  const Collection<Event>& events,
                                  int playerId)
{
    const bool inMatches = std::any_of(matches.begin(), matches.end(),
                                       [playerId](const auto& m) { return m && isMemberInMatch(*m, playerId); });
    if (inMatches) {
        return true;
    }

    for (const auto& event : events) {
        if (auto training = std::dynamic_pointer_cast<TrainingSession>(event)) {
            if (isMemberInTraining(*training, playerId)) {
                return true;
            }
        }
        if (auto tournament = std::dynamic_pointer_cast<Tournament>(event)) {
            if (tournament->hasParticipant(playerId)) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

ChessClub::ChessClub(std::string_view name)
    : _clubName(name)
{
}

std::string_view ChessClub::getName() const { return _clubName; }
size_t ChessClub::getPlayerCount() const { return _players.size(); }
size_t ChessClub::getEventCount() const { return _events.size(); }
size_t ChessClub::getMatchCount() const { return _matches.size(); }

const Collection<Member>& ChessClub::getPlayers() const { return _players; }
const Collection<Event>& ChessClub::getEvents() const { return _events; }
const Collection<Match>& ChessClub::getMatches() const { return _matches; }

int ChessClub::nextPlayerId() const
{
    int id = 1;
    while (findPlayerById(id)) {
        ++id;
    }
    return id;
}

int ChessClub::nextEventId() const
{
    int id = 1;
    while (findEventById(id)) {
        ++id;
    }
    return id;
}

int ChessClub::nextMatchId() const
{
    int id = 1;
    while (findMatchById(id)) {
        ++id;
    }
    return id;
}

void ChessClub::addPlayer(std::shared_ptr<Member> player) { _players.add(player); }
void ChessClub::addEvent(std::shared_ptr<Event> event) { _events.add(event); }
void ChessClub::addMatch(std::shared_ptr<Match> match) { _matches.add(match); }

std::shared_ptr<Member> ChessClub::findPlayerById(int id) const
{
    return _players.find([id](const std::shared_ptr<Member>& player) {
        return player->getId() == id;
    });
}

std::shared_ptr<Event> ChessClub::findEventById(int id) const
{
    return _events.find([id](const std::shared_ptr<Event>& event) {
        return event->getId() == id;
    });
}

std::shared_ptr<Match> ChessClub::findMatchById(int id) const
{
    return _matches.find([id](const std::shared_ptr<Match>& match) {
        return match->getId() == id;
    });
}

std::shared_ptr<Tournament> ChessClub::findTournamentById(int id) const
{
    return std::dynamic_pointer_cast<Tournament>(findEventById(id));
}

std::string ChessClub::findTimeConflict(int memberId, std::time_t startTime, std::time_t endTime,
                                        bool ignoreMatch, int ignoreMatchId,
                                        bool ignoreTraining, int ignoreTrainingId) const
{
    if (memberId <= 0) {
        return {};
    }

    auto member = findPlayerById(memberId);
    const std::string memberLabel = member ? member->getFullName() : std::format("ID {}", memberId);

    for (const auto& match : _matches) {
        if (!match || match->isArchived() || match->getResult().isPlayed()) {
            continue;
        }
        if (ignoreMatch && match->getId() == ignoreMatchId) {
            continue;
        }
        if (!isMemberInMatch(*match, memberId)) {
            continue;
        }

        Tournament::TimeControl ctrl = Tournament::TimeControl::Rapid;
        if (match->getTournamentId() > 0) {
            if (auto t = findTournamentById(match->getTournamentId())) {
                ctrl = t->getTimeControl();
            }
        }

        const std::time_t mStart = dateTimeToTimeT(match->getDate());
        const std::time_t mEnd = mStart + static_cast<std::time_t>(matchDurationMinutes(ctrl)) * 60;
        if (intervalsOverlap(startTime, endTime, mStart, mEnd)) {
            return std::format("{} уже занят в партии #{} ({})",
                               memberLabel, match->getId(), match->getDate().toString());
        }
    }

    for (const auto& ev : _events) {
        auto tr = std::dynamic_pointer_cast<TrainingSession>(ev);
        if (!tr || tr->isArchived()) {
            continue;
        }
        if (ignoreTraining && tr->getId() == ignoreTrainingId) {
            continue;
        }
        if (!isMemberInTraining(*tr, memberId)) {
            continue;
        }

        std::time_t tStart = 0;
        if (!parseTrainingStartTime(*tr, tStart)) {
            continue;
        }
        const std::time_t tEnd = tStart + static_cast<std::time_t>(std::max(15, tr->getDurationMinutes())) * 60;
        if (intervalsOverlap(startTime, endTime, tStart, tEnd)) {
            return std::format("{} уже занят на тренировке «{}»",
                               memberLabel, std::string_view(tr->getTitle()));
        }
    }

    return {};
}

std::string ChessClub::findMatchConflict(int whiteId, int blackId, const DateTime& date,
                                       Tournament::TimeControl control, int ignoreMatchId) const
{
    const std::time_t start = dateTimeToTimeT(date);
    const std::time_t end = start + static_cast<std::time_t>(matchDurationMinutes(control)) * 60;

    if (const std::string c1 = findTimeConflict(whiteId, start, end, true, ignoreMatchId, false, -1); !c1.empty()) {
        return c1;
    }
    return findTimeConflict(blackId, start, end, true, ignoreMatchId, false, -1);
}

bool ChessClub::removePlayer(int id)
{
    auto member = findPlayerById(id);
    if (!member) {
        return false;
    }

    if (hasPlayerHistoryInCollection(_matches, _events, id)) {
        member->setArchived(true);
        return true;
    }

    _players.removeIf([id](const std::shared_ptr<Member>& player) {
        return player->getId() == id;
    });

    recalculateStatistics();
    return true;
}

bool ChessClub::removeEvent(int id)
{
    auto event = findEventById(id);
    if (!event) {
        return false;
    }

    if (auto tournament = std::dynamic_pointer_cast<Tournament>(event)) {
        bool hasPlayedMatches = false;
        std::vector<int> unplayedMatchIds;

        for (const auto& match : tournament->getMatches()) {
            if (!match) {
                continue;
            }
            if (match->getResult().isPlayed()) {
                hasPlayedMatches = true;
                match->setTournamentId(0);
                match->setArchived(true);
            } else {
                unplayedMatchIds.push_back(match->getId());
            }
        }

        for (int matchId : unplayedMatchIds) {
            removeMatch(matchId);
        }

        if (hasPlayedMatches || !tournament->getMatches().empty()) {
            tournament->setArchived(true);
            recalculateStatistics();
            return true;
        }
    }

    _events.removeIf([id](const std::shared_ptr<Event>& item) {
        return item->getId() == id;
    });

    recalculateStatistics();
    return true;
}

bool ChessClub::removeMatch(int id)
{
    auto match = findMatchById(id);
    if (!match) {
        return false;
    }

    if (match->getResult().isPlayed()) {
        match->setArchived(true);
        return true;
    }

    _matches.removeIf([id](const std::shared_ptr<Match>& item) {
        return item->getId() == id;
    });

    for (const auto& event : _events) {
        if (auto tournament = std::dynamic_pointer_cast<Tournament>(event)) {
            tournament->removeMatch(id);
        }
    }

    recalculateStatistics();
    return true;
}

bool ChessClub::archivePlayer(int id) const
{
    auto member = findPlayerById(id);
    if (!member) {
        return false;
    }
    member->setArchived(true);
    return true;
}

bool ChessClub::unarchivePlayer(int id) const
{
    auto member = findPlayerById(id);
    if (!member) {
        return false;
    }
    member->setArchived(false);
    return true;
}

bool ChessClub::archiveEvent(int id) const
{
    auto event = findEventById(id);
    if (!event) {
        return false;
    }
    event->setArchived(true);
    return true;
}

bool ChessClub::unarchiveEvent(int id)
{
    auto event = findEventById(id);
    if (!event) {
        return false;
    }
    event->setArchived(false);

    if (auto tournament = std::dynamic_pointer_cast<Tournament>(event)) {
        for (const auto& match : tournament->getMatches()) {
            if (match && match->isArchived()) {
                match->setArchived(false);
            }
        }
        for (const auto& match : _matches) {
            if (match && match->getTournamentId() == id && match->isArchived()) {
                match->setArchived(false);
            }
        }
    }

    recalculateStatistics();
    return true;
}

bool ChessClub::archiveMatch(int id) const
{
    auto match = findMatchById(id);
    if (!match) {
        return false;
    }
    match->setArchived(true);
    return true;
}

bool ChessClub::unarchiveMatch(int id)
{
    auto match = findMatchById(id);
    if (!match) {
        return false;
    }
    match->setArchived(false);
    if (match->getTournamentId() > 0 && !findTournamentById(match->getTournamentId())) {
        match->setTournamentId(0);
    }
    recalculateStatistics();
    return true;
}

bool ChessClub::enrollPlayer(int tournamentId, int playerId) const
{
    auto tournament = findTournamentById(tournamentId);
    if (!tournament || tournament->isArchived()) {
        return false;
    }

    auto member = findPlayerById(playerId);
    if (!member || !std::dynamic_pointer_cast<Player>(member) || member->isArchived()) {
        return false;
    }

    if (tournament->hasParticipant(playerId)) {
        return false;
    }

    try {
        *tournament += member;
    } catch (const ChessException&) {
        return false;
    }

    return true;
}

bool ChessClub::withdrawPlayer(int tournamentId, int playerId)
{
    auto tournament = findTournamentById(tournamentId);
    if (!tournament) {
        return false;
    }

    std::vector<int> matchIds;
    for (const auto& match : tournament->getMatches()) {
        if (match->getWhitePlayer()->getId() == playerId
            || match->getBlackPlayer()->getId() == playerId) {
            if (!match->getResult().isPlayed()) {
                matchIds.push_back(match->getId());
            } else {
                match->setTournamentId(0);
                match->setArchived(true);
            }
        }
    }
    for (int matchId : matchIds) {
        removeMatch(matchId);
    }

    return tournament->removeParticipant(playerId);
}

bool ChessClub::enrollInTraining(int trainingId, int memberId, std::string* conflictReason) const
{
    auto tr = std::dynamic_pointer_cast<TrainingSession>(findEventById(trainingId));
    auto member = findPlayerById(memberId);
    if (!tr || tr->isArchived() || !member || member->isArchived()) {
        return false;
    }

    for (const auto& p : tr->getParticipants()) {
        if (p && p->getId() == memberId) {
            return false;
        }
    }

    if (std::time_t start = 0; parseTrainingStartTime(*tr, start)) {
        const std::time_t end = start + static_cast<std::time_t>(std::max(15, tr->getDurationMinutes())) * 60;
        if (const std::string conflict = findTimeConflict(memberId, start, end, false, -1, true, trainingId);
            !conflict.empty()) {
            if (conflictReason) {
                *conflictReason = conflict;
            }
            return false;
        }
    }

    *tr += member;
    return true;
}

void ChessClub::createMatch(int id, std::shared_ptr<Player> white, std::shared_ptr<Player> black, const DateTime& date)
{
    if (!white || !black || white->isArchived() || black->isArchived()) {
        throw InvalidDataException("нельзя создать партию с архивным игроком");
    }

    if (const std::string conflict = findMatchConflict(white->getId(), black->getId(), date, Tournament::TimeControl::Rapid);
        !conflict.empty()) {
        throw InvalidDataException(conflict);
    }

    _matches.add(std::make_shared<Match>(id, white, black, date));
}

bool ChessClub::createMatchInTournament(int matchId, int tournamentId, int whiteId, int blackId, const DateTime& date)
{
    auto tournament = findTournamentById(tournamentId);
    if (!tournament || tournament->isArchived()) {
        return false;
    }

    auto white = std::dynamic_pointer_cast<Player>(findPlayerById(whiteId));
    auto black = std::dynamic_pointer_cast<Player>(findPlayerById(blackId));
    if (!white || !black || whiteId == blackId || white->isArchived() || black->isArchived()) {
        return false;
    }

    if (!tournament->hasParticipant(whiteId) || !tournament->hasParticipant(blackId)) {
        return false;
    }

    if (!findMatchConflict(whiteId, blackId, date, tournament->getTimeControl()).empty()) {
        return false;
    }

    auto match = std::make_shared<Match>(matchId, white, black, date);
    match->setTournamentId(tournamentId);
    _matches.add(match);
    *tournament += match;

    return true;
}

bool ChessClub::setMatchResult(int matchId, MatchResult::Result result, int kOverride)
{
    auto match = findMatchById(matchId);
    if (!match || match->getResult().isPlayed()) {
        return false;
    }

    if (match->hasGame()) {
        return false;
    }

    match->setResult(result);
    applyElo(*match, kOverride);

    return true;
}

void ChessClub::applyElo(const Match& match, int kOverride)
{
    int k = 20;
    Elo::Discipline discipline = Elo::Discipline::Classical;

    if (auto tournament = findTournamentById(match.getTournamentId())) {
        switch (tournament->getTimeControl()) {
        case Tournament::TimeControl::Blitz:
            discipline = Elo::Discipline::Blitz;
            break;
        case Tournament::TimeControl::Rapid:
            discipline = Elo::Discipline::Rapid;
            break;
        case Tournament::TimeControl::Classic:
            discipline = Elo::Discipline::Classical;
            break;
        }
        k = Elo::kFactor(static_cast<int>(tournament->getTimeControl()));
    }

    if (kOverride > 0) {
        k = kOverride;
    }

    Elo::applyMatch(const_cast<Match&>(match), k, discipline);
    recalculateStatistics();
}

void ChessClub::applyGameResult(Match& match)
{
    auto game = match.game();
    if (!game || !game->isOver()) {
        return;
    }

    using enum MatchResult::Result;
    if (game->whiteWon()) {
        match.setResult(WhiteWin);
    } else if (game->blackWon()) {
        match.setResult(BlackWin);
    } else {
        match.setResult(Draw);
    }

    applyElo(match);
}

bool ChessClub::playMove(int matchId, const std::string& uci)
{
    auto match = findMatchById(matchId);
    if (!match || !match->hasGame() || match->getResult().isPlayed()) {
        return false;
    }

    if (!match->game()->makeMove(uci)) {
        return false;
    }

    if (match->game()->isOver()) {
        applyGameResult(*match);
    }

    return true;
}

bool ChessClub::resignMatch(int matchId, bool whiteSide)
{
    auto match = findMatchById(matchId);
    if (!match || !match->hasGame() || match->getResult().isPlayed()) {
        return false;
    }

    match->game()->resign(whiteSide);
    applyGameResult(*match);
    return true;
}

bool ChessClub::agreeDraw(int matchId)
{
    auto match = findMatchById(matchId);
    if (!match || !match->hasGame() || match->getResult().isPlayed()) {
        return false;
    }

    match->game()->agreeDraw();
    applyGameResult(*match);
    return true;
}

bool ChessClub::undoMove(int matchId) const
{
    auto match = findMatchById(matchId);
    if (!match || !match->hasGame() || match->getResult().isPlayed()) {
        return false;
    }

    return match->game()->undoMove();
}

void ChessClub::recalculateStatistics()
{
    for (const auto& member : _players) {
        member->resetStatistics();
    }

    for (const auto& match : _matches) {
        const auto result = match->getResult();
        if (!result.isPlayed()) {
            continue;
        }
        match->getWhitePlayer()->recordGame(result.getWhiteScore());
        match->getBlackPlayer()->recordGame(result.getBlackScore());
    }
}

std::vector<std::shared_ptr<Member>> ChessClub::sortedPlayers(SortKey key, bool ascending) const
{
    std::vector<std::shared_ptr<Member>> result(_players.begin(), _players.end());

    const auto comparator = [key](const std::shared_ptr<Member>& lhs,
                                  const std::shared_ptr<Member>& rhs) {
        using enum SortKey;
        switch (key) {
        case ById:     return lhs->getId() < rhs->getId();
        case ByName:   return lhs->getFullName() < rhs->getFullName();
        case ByRating: return lhs->calculateMetric() < rhs->calculateMetric();
        case ByScore:  return lhs->getScore() < rhs->getScore();
        }
        return false;
    };

    std::sort(result.begin(), result.end(), comparator);
    if (!ascending) {
        std::reverse(result.begin(), result.end());
    }

    return result;
}

std::vector<std::shared_ptr<Match>> ChessClub::matchesOfPlayer(int playerId) const
{
    std::vector<std::shared_ptr<Match>> result;

    for (const auto& match : _matches) {
        if (match->getWhitePlayer()->getId() == playerId
            || match->getBlackPlayer()->getId() == playerId) {
            result.push_back(match);
        }
    }

    return result;
}

void ChessClub::renumberIds()
{
    std::map<int, int> eventMap;

    std::vector<std::shared_ptr<Event>> events(_events.begin(), _events.end());
    std::sort(events.begin(), events.end(),
              [](const std::shared_ptr<Event>& a, const std::shared_ptr<Event>& b) {
                  return a->getId() < b->getId();
              });

    int nextEvent = 1;
    for (const auto& event : events) {
        eventMap[event->getId()] = nextEvent;
        event->_id = nextEvent;
        ++nextEvent;
    }

    std::vector<std::shared_ptr<Member>> members(_players.begin(), _players.end());
    std::sort(members.begin(), members.end(),
              [](const std::shared_ptr<Member>& a, const std::shared_ptr<Member>& b) {
                  return a->getId() < b->getId();
              });

    int nextMember = 1;
    for (const auto& member : members) {
        member->_id = nextMember;
        ++nextMember;
    }

    std::vector<std::shared_ptr<Match>> matches(_matches.begin(), _matches.end());
    std::sort(matches.begin(), matches.end(),
              [](const std::shared_ptr<Match>& a, const std::shared_ptr<Match>& b) {
                  return a->getId() < b->getId();
              });

    int nextMatch = 1;
    for (const auto& match : matches) {
        const int oldTournament = match->getTournamentId();
        match->_id = nextMatch;
        ++nextMatch;

        if (oldTournament > 0) {
            const auto it = eventMap.find(oldTournament);
            match->setTournamentId(it != eventMap.end() ? it->second : -1);
        }
    }
}

void ChessClub::printAllPlayers() const
{
    std::cout << "\nУчастники:\n";
    _players.print();
}

void ChessClub::printAllEvents() const
{
    std::cout << "\nСобытия:\n";
    _events.print();
}

void ChessClub::printAllMatches() const
{
    std::cout << "\nМатчи:\n";
    _matches.print();
}

ChessClub& ChessClub::operator+=(std::shared_ptr<Member> player)
{
    addPlayer(player);
    return *this;
}

ChessClub& ChessClub::operator+=(std::shared_ptr<Event> event)
{
    addEvent(event);
    return *this;
}

ChessClub& ChessClub::operator+=(std::shared_ptr<Match> match)
{
    addMatch(match);
    return *this;
}