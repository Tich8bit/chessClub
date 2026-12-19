#ifndef MAINWINDOWTOURNAMENTS_H
#define MAINWINDOWTOURNAMENTS_H

#include <QSet>
#include <QString>
#include <QStringList>

class MainWindow;
class QWidget;
class chessClub;

struct MainWindowTab;

namespace main_window_tournaments {

QStringList tournamentHeaders();
QString tournamentStatusLabel(const chessClub *club, const QSet<int> &finishedTournaments, int tournamentId);
void refreshTournaments(MainWindow &window, const chessClub &club, MainWindowTab &tournamentsTab, const QSet<int> &finishedTournaments);
void addTournament(MainWindow &window, chessClub &club);
void editTournamentTitle(MainWindow &window, const chessClub &club, int tournamentId);
void finishTournament(MainWindow &window, const chessClub &club, QSet<int> &finishedTournaments, int tournamentId);
void deleteTournament(MainWindow &window, chessClub &club, QSet<int> &finishedTournaments, int tournamentId);
void enrollPlayer(MainWindow &window, chessClub &club, const QSet<int> &finishedTournaments, int tournamentId);
void showTournamentInfo(MainWindow &window, chessClub &club, QSet<int> &finishedTournaments, int tournamentId);
void openTournamentMatch(MainWindow &window, chessClub &club, QWidget *parent, int tournamentId, int matchId);

} // namespace main_window_tournaments

#endif
