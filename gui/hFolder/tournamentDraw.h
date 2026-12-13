#pragma once

#include <QMap>
#include <QPair>
#include <QSet>
#include <QVector>
#include <memory>

class Match;
class Tournament;

namespace tournament_draw {

struct TournamentEloEntry {
    int beforeRating = 0;
    int afterRating = 0;
    int delta = 0;
};

QSet<int> &eloAppliedTournaments();

const QMap<int, TournamentEloEntry> &tournamentEloChanges(int tournamentId);

const QMap<int, QMap<int, TournamentEloEntry>> &allTournamentEloHistory();

void clearEloHistory();

void setTournamentEloEntry(int tournamentId, int playerId, const TournamentEloEntry &entry);

QVector<QVector<std::shared_ptr<Match>>> splitTournamentStages(
    const std::shared_ptr<Tournament> &tournament,
    const QVector<std::shared_ptr<Match>> &validMatches);

QVector<QPair<int, int>> generateDrawPairs(const std::shared_ptr<Tournament> &tournament);

bool isTournamentCompleted(const std::shared_ptr<Tournament> &tournament);

void applyTournamentEloIfCompleted(const std::shared_ptr<Tournament> &tournament);

} // namespace tournament_draw