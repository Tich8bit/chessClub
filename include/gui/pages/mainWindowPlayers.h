#ifndef MAINWINDOWPLAYERS_H
#define MAINWINDOWPLAYERS_H

#include <QStringList>

class MainWindow;
class chessClub;

struct MainWindowTab;

namespace main_window_players {

QStringList playerHeaders();
void refreshPlayers(const MainWindow &window, const chessClub &club, MainWindowTab &playersTab);
void addPlayer(MainWindow &window, chessClub &club);
void editPlayer(MainWindow &window, const chessClub &club, int id);
void showPlayerHistory(MainWindow &window, const chessClub &club, int id);
void deletePlayer(MainWindow &window, chessClub &club, int id);

} // namespace main_window_players

#endif
