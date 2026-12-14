cmake_minimum_required(VERSION 3.16)
project(chessClub LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

set(CLUB_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/analytics.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/chessboard.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/chessClub.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/clubMatchService.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/clubTournamentService.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/chessgame.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/chessmove.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/chesspiece.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/dateTime.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/elo.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/files.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/match.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/matchResult.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/player.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/ratings.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/roundRobinSystem.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/swissSystem.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/knockoutSystem.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/tournament.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder/tournamentSystem.cpp
)

set(GUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/gui)

set(GUI_SOURCES
    ${GUI_DIR}/cppFolder/main.cpp
    ${GUI_DIR}/cppFolder/mainwindow.cpp
    ${GUI_DIR}/cppFolder/mainWindowMatches.cpp
    ${GUI_DIR}/cppFolder/mainWindowExtraTabs.cpp
    ${GUI_DIR}/cppFolder/mainWindowPlayers.cpp
    ${GUI_DIR}/cppFolder/mainWindowTournaments.cpp
    ${GUI_DIR}/cppFolder/chestablemodel.cpp
    ${GUI_DIR}/cppFolder/addPlayerDialog.cpp
    ${GUI_DIR}/cppFolder/addTournamentDialog.cpp
    ${GUI_DIR}/cppFolder/createMatchDialog.cpp
    ${GUI_DIR}/cppFolder/resultDialog.cpp
    ${GUI_DIR}/cppFolder/gamedialog.cpp
    ${GUI_DIR}/cppFolder/gameDialogHelpers.cpp
    ${GUI_DIR}/cppFolder/gameDialogReplay.cpp
    ${GUI_DIR}/cppFolder/chessboardwidget.cpp
    ${GUI_DIR}/cppFolder/schedulevalidator.cpp
    ${GUI_DIR}/cppFolder/mainWindowUiHelpers.cpp
    ${GUI_DIR}/cppFolder/tournamentDraw.cpp
    ${GUI_DIR}/cppFolder/mainWindowCalendar.cpp
    ${GUI_DIR}/cppFolder/matchprotocol.cpp
)

set(GUI_HEADERS
    ${GUI_DIR}/hFolder/mainwindow.h
    ${GUI_DIR}/hFolder/mainWindowMatches.h
    ${GUI_DIR}/hFolder/mainWindowExtraTabs.h
    ${GUI_DIR}/hFolder/mainWindowPlayers.h
    ${GUI_DIR}/hFolder/mainWindowTournaments.h
    ${GUI_DIR}/hFolder/addPlayerDialog.h
    ${GUI_DIR}/hFolder/addTournamentDialog.h
    ${GUI_DIR}/hFolder/createMatchDialog.h
    ${GUI_DIR}/hFolder/resultDialog.h
    ${GUI_DIR}/hFolder/gamedialog.h
    ${GUI_DIR}/hFolder/gameDialogHelpers.h
    ${GUI_DIR}/hFolder/gameDialogReplay.h
    ${GUI_DIR}/hFolder/chessboardwidget.h
)

add_executable(chessClubGui
    ${CLUB_SOURCES}
    ${GUI_SOURCES}
    ${GUI_HEADERS}
)

target_include_directories(chessClubGui PRIVATE
    ${GUI_DIR}/hFolder
    ${GUI_DIR}/cppFolder
    ${CMAKE_CURRENT_SOURCE_DIR}/cppFolder
    ${CMAKE_CURRENT_SOURCE_DIR}/hFolder
    ${GUI_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(chessClubGui PRIVATE Qt6::Widgets)
