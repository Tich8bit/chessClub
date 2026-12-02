#pragma once

#include <QPair>
#include <QSet>
#include <QVector>
#include <memory>

class Match;
class Tournament;

namespace tournament_draw {

QSet<int> &eloAppliedTournaments();

QVector<QVector<std::shared_ptr<Match>>> splitTournamentStages(
    const std::shared_ptr<Tournament> &tournament,
    const QVector<std::shared_ptr<Match>> &validMatches);

QVector<QPair<int, int>> generateDrawPairs(const std::shared_ptr<Tournament> &tournament);

bool isTournamentCompleted(const std::shared_ptr<Tournament> &tournament);

void applyTournamentEloIfCompleted(const std::shared_ptr<Tournament> &tournament);

} // namespace tournament_draw