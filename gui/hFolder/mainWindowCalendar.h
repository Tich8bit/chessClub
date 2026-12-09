#pragma once

#include <QDate>
#include <QMap>

#include "tournament.h"

class ChessClub;
class MainWindow;
class QScrollArea;
class QWidget;

namespace main_window_calendar {

QDate mondayOfWeek(const QDate &d);

QWidget *buildCalendarTab(
    MainWindow &window,
    QDate &weekStart,
    QScrollArea *&calendarScroll);

void refreshCalendar(
    [[maybe_unused]] const MainWindow &window,
    const ChessClub *club,
    QScrollArea *calendarScroll,
    const QWidget *calendarPage,
    QDate &weekStart,
    const QMap<int, Tournament::TimeControl> &standaloneMatchControls);

} // namespace main_window_calendar