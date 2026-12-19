#pragma once

class chessClub;
class MainWindow;
class QTabWidget;

namespace main_window_extra_tabs {

void appendExtraTabs(MainWindow &win, const chessClub *club, QTabWidget &tabs);
void refreshExtraTabs(MainWindow &win, const chessClub *club, const QTabWidget &tabs);

} // namespace main_window_extra_tabs
