#pragma once

#include <QString>

class chessClub;
class MainWindow;
class QTabWidget;

namespace main_window_extra_tabs {

void appendExtraTabs(MainWindow &win, const chessClub *club, QTabWidget &tabs);
void refreshExtraTabs(const MainWindow &win, const chessClub *club, const QTabWidget &tabs);
void openTextFileDialog(MainWindow &win, const QString &title, const QString &path);

} // namespace main_window_extra_tabs