#pragma once

#include <QMap>

#include "tournament.h"

class chessClub;
class MainWindow;
struct MainWindowTab;

namespace main_window_matches {

void addMatch(MainWindow &win,
              chessClub &club,
              QMap<int, Tournament::TimeControl> &standaloneControls);

void playMatch(MainWindow &win,
               const chessClub &club,
               const MainWindowTab &matchesTab,
               const QMap<int, Tournament::TimeControl> &standaloneControls);

void deleteMatch(MainWindow &win,
                 chessClub &club,
                 const MainWindowTab &matchesTab,
                 QMap<int, Tournament::TimeControl> &standaloneControls);

void saveMatchProtocolAction(MainWindow &win,
                             const chessClub &club,
                             const MainWindowTab &matchesTab);

void viewMatchProtocolAction(MainWindow &win,
                             const chessClub &club,
                             const MainWindowTab &matchesTab);

void refreshMatches(MainWindow &win,
                    const chessClub &club,
                    MainWindowTab &matchesTab);

} // namespace main_window_matches