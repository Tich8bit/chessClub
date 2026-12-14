cmake_minimum_required(VERSION 3.16)
project(chessClub LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

set(CLUB_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/analytics.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/chessboard.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/chessClub.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/clubMatchService.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/clubTournamentService.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/chessgame.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/chessmove.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/chesspiece.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/dateTime.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/elo.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/files.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/match.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/matchResult.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/player.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/ratings.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/roundRobinSystem.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/swissSystem.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/knockoutSystem.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/tournament.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder/tournamentSystem.cpp
)

set(GUI_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/main.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/mainwindow.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/mainWindowMatches.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/mainWindowExtraTabs.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/mainWindowPlayers.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/mainWindowTournaments.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/chestablemodel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/addPlayerDialog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/addTournamentDialog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/createMatchDialog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/resultDialog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/gamedialog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/gameDialogHelpers.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/gameDialogReplay.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/chessboardwidget.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/schedulevalidator.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/mainWindowUiHelpers.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/tournamentDraw.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/mainWindowCalendar.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/matchprotocol.cpp
)

set(GUI_HEADERS
    ${CMAKE_CURRENT_SOURCE_DIR}/hFolder/mainwindow.h
    ${CMAKE_CURRENT_SOURCE_DIR}/hFolder/mainWindowMatches.h
    ${CMAKE_CURRENT_SOURCE_DIR}/hFolder/mainWindowExtraTabs.h
    ${CMAKE_CURRENT_SOURCE_DIR}/hFolder/mainWindowPlayers.h
    ${CMAKE_CURRENT_SOURCE_DIR}/hFolder/mainWindowTournaments.h
    ${CMAKE_CURRENT_SOURCE_DIR}/hFolder/addPlayerDialog.h
    ${CMAKE_CURRENT_SOURCE_DIR}/hFolder/addTournamentDialog.h
    ${CMAKE_CURRENT_SOURCE_DIR}/hFolder/createMatchDialog.h
    ${CMAKE_CURRENT_SOURCE_DIR}/hFolder/resultDialog.h
    ${CMAKE_CURRENT_SOURCE_DIR}/hFolder/gamedialog.h
    ${CMAKE_CURRENT_SOURCE_DIR}/hFolder/gameDialogHelpers.h
    ${CMAKE_CURRENT_SOURCE_DIR}/hFolder/gameDialogReplay.h
    ${CMAKE_CURRENT_SOURCE_DIR}/hFolder/chessboardwidget.h
)

add_executable(chessClubGui
    ${CLUB_SOURCES}
    ${GUI_SOURCES}
    ${GUI_HEADERS}
)

target_include_directories(chessClubGui PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/hFolder
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder
    ${CMAKE_CURRENT_SOURCE_DIR}/../cppFolder
    ${CMAKE_CURRENT_SOURCE_DIR}/../hFolder
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_link_libraries(chessClubGui PRIVATE Qt6::Widgets)
