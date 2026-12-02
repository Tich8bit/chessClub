cmake_minimum_required(VERSION 3.16)

set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

set(PROJECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(GUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

set(CORE_SOURCES
    "${PROJECT_ROOT}/cppFolder/analytics.cpp"
    "${PROJECT_ROOT}/cppFolder/chessboard.cpp"
    "${PROJECT_ROOT}/cppFolder/chessClub.cpp"
    "${PROJECT_ROOT}/cppFolder/chessgame.cpp"
    "${PROJECT_ROOT}/cppFolder/chessmove.cpp"
    "${PROJECT_ROOT}/cppFolder/chesspiece.cpp"
    "${PROJECT_ROOT}/cppFolder/coach.cpp"
    "${PROJECT_ROOT}/cppFolder/dateTime.cpp"
    "${PROJECT_ROOT}/cppFolder/elo.cpp"
    "${PROJECT_ROOT}/cppFolder/event.cpp"
    "${PROJECT_ROOT}/cppFolder/files.cpp"
    "${PROJECT_ROOT}/cppFolder/match.cpp"
    "${PROJECT_ROOT}/cppFolder/matchResult.cpp"
    "${PROJECT_ROOT}/cppFolder/member.cpp"
    "${PROJECT_ROOT}/cppFolder/player.cpp"
    "${PROJECT_ROOT}/cppFolder/ratings.cpp"
    "${PROJECT_ROOT}/cppFolder/specialization.cpp"
    "${PROJECT_ROOT}/cppFolder/tournament.cpp"
    "${PROJECT_ROOT}/cppFolder/tournamentSystem.cpp"
    "${PROJECT_ROOT}/cppFolder/trainingSession.cpp"
)

set(GUI_SOURCES
    "${GUI_DIR}/cppFolder/main.cpp"
    "${GUI_DIR}/cppFolder/mainwindow.cpp"
    "${GUI_DIR}/cppFolder/chestablemodel.cpp"
    "${GUI_DIR}/cppFolder/dialogs.cpp"
    "${GUI_DIR}/cppFolder/gamedialog.cpp"
    "${GUI_DIR}/cppFolder/chessboardwidget.cpp"
    "${GUI_DIR}/cppFolder/schedulevalidator.cpp"
    "${GUI_DIR}/cppFolder/mainWindowUiHelpers.cpp"
    "${GUI_DIR}/cppFolder/tournamentDraw.cpp"
    "${GUI_DIR}/cppFolder/mainWindowCalendar.cpp"
)

set(GUI_HEADERS
    "${GUI_DIR}/hFolder/mainwindow.h"
    "${GUI_DIR}/hFolder/gamedialog.h"
    "${GUI_DIR}/hFolder/chessboardwidget.h"
    "${GUI_DIR}/hFolder/chestablemodel.h"
    "${GUI_DIR}/hFolder/dialogs.h"
    "${GUI_DIR}/hFolder/schedulevalidator.h"
    "${GUI_DIR}/hFolder/mainWindowUiHelpers.h"
    "${GUI_DIR}/hFolder/tournamentDraw.h"
    "${GUI_DIR}/hFolder/mainWindowCalendar.h"
)

qt_add_executable(chessClubGui
    ${CORE_SOURCES}
    ${GUI_SOURCES}
    ${GUI_HEADERS}
)

target_include_directories(chessClubGui PRIVATE
    "${PROJECT_ROOT}/hFolder"
    "${GUI_DIR}/hFolder"
)

target_link_libraries(chessClubGui PRIVATE Qt6::Widgets)