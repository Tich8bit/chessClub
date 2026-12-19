cmake_minimum_required(VERSION 3.16)
project(chessClub LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

set(SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(INC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include)

set(CLUB_SOURCES
    ${SRC_DIR}/models/chess/chessboard.cpp
    ${SRC_DIR}/models/chess/chessgame.cpp
    ${SRC_DIR}/models/chess/chessmove.cpp
    ${SRC_DIR}/models/chess/chesspiece.cpp

    ${SRC_DIR}/models/club/dateTime.cpp
    ${SRC_DIR}/models/club/match.cpp
    ${SRC_DIR}/models/club/matchResult.cpp
    ${SRC_DIR}/models/club/player.cpp
    ${SRC_DIR}/models/club/ratings.cpp

    ${SRC_DIR}/models/tournament/knockoutSystem.cpp
    ${SRC_DIR}/models/tournament/roundRobinSystem.cpp
    ${SRC_DIR}/models/tournament/swissSystem.cpp
    ${SRC_DIR}/models/tournament/tournament.cpp
    ${SRC_DIR}/models/tournament/tournamentSystem.cpp

    ${SRC_DIR}/services/analytics/analytics.cpp
    ${SRC_DIR}/services/club/chessClub.cpp
    ${SRC_DIR}/services/club/clubMatchService.cpp
    ${SRC_DIR}/services/club/clubTournamentService.cpp
    ${SRC_DIR}/services/storage/files.cpp

    ${SRC_DIR}/common/elo.cpp
)

set(GUI_SOURCES
    ${SRC_DIR}/gui/app/main.cpp
    ${SRC_DIR}/gui/app/mainwindow.cpp

    ${SRC_DIR}/gui/pages/mainWindowCalendar.cpp
    ${SRC_DIR}/gui/pages/mainWindowExtraTabs.cpp
    ${SRC_DIR}/gui/pages/mainWindowMatches.cpp
    ${SRC_DIR}/gui/pages/mainWindowPlayers.cpp
    ${SRC_DIR}/gui/pages/mainWindowTournaments.cpp
    ${SRC_DIR}/gui/pages/mainWindowUiHelpers.cpp

    ${SRC_DIR}/gui/dialogs/addPlayerDialog.cpp
    ${SRC_DIR}/gui/dialogs/addTournamentDialog.cpp
    ${SRC_DIR}/gui/dialogs/createMatchDialog.cpp
    ${SRC_DIR}/gui/dialogs/dialogUiHelpers.cpp
    ${SRC_DIR}/gui/dialogs/gamedialog.cpp
    ${SRC_DIR}/gui/dialogs/gameDialogHelpers.cpp
    ${SRC_DIR}/gui/dialogs/gameDialogReplay.cpp
    ${SRC_DIR}/gui/dialogs/resultDialog.cpp

    ${SRC_DIR}/gui/widgets/chessboardwidget.cpp
    ${SRC_DIR}/gui/widgets/chestablemodel.cpp

    ${SRC_DIR}/gui/helpers/matchprotocol.cpp
    ${SRC_DIR}/gui/helpers/schedulevalidator.cpp
    ${SRC_DIR}/gui/helpers/tournamentDraw.cpp
)

set(GUI_HEADERS
    ${INC_DIR}/gui/app/mainwindow.h

    ${INC_DIR}/gui/pages/mainWindowCalendar.h
    ${INC_DIR}/gui/pages/mainWindowExtraTabs.h
    ${INC_DIR}/gui/pages/mainWindowMatches.h
    ${INC_DIR}/gui/pages/mainWindowPlayers.h
    ${INC_DIR}/gui/pages/mainWindowTournaments.h
    ${INC_DIR}/gui/pages/mainWindowUiHelpers.h

    ${INC_DIR}/gui/dialogs/addPlayerDialog.h
    ${INC_DIR}/gui/dialogs/addTournamentDialog.h
    ${INC_DIR}/gui/dialogs/createMatchDialog.h
    ${INC_DIR}/gui/dialogs/dialogUiHelpers.h
    ${INC_DIR}/gui/dialogs/gamedialog.h
    ${INC_DIR}/gui/dialogs/gameDialogHelpers.h
    ${INC_DIR}/gui/dialogs/gameDialogReplay.h
    ${INC_DIR}/gui/dialogs/resultDialog.h

    ${INC_DIR}/gui/widgets/chessboardwidget.h
    ${INC_DIR}/gui/widgets/chestablemodel.h

    ${INC_DIR}/gui/helpers/matchprotocol.h
    ${INC_DIR}/gui/helpers/schedulevalidator.h
    ${INC_DIR}/gui/helpers/tournamentDraw.h
)

add_executable(chessClubGui
    ${CLUB_SOURCES}
    ${GUI_SOURCES}
    ${GUI_HEADERS}
)

target_include_directories(chessClubGui PRIVATE
    ${INC_DIR}
    ${INC_DIR}/common
    ${INC_DIR}/exceptions
    ${INC_DIR}/models/chess
    ${INC_DIR}/models/club
    ${INC_DIR}/models/tournament
    ${INC_DIR}/services/analytics
    ${INC_DIR}/services/club
    ${INC_DIR}/services/storage

    ${INC_DIR}/gui
    ${INC_DIR}/gui/app
    ${INC_DIR}/gui/pages
    ${INC_DIR}/gui/dialogs
    ${INC_DIR}/gui/widgets
    ${INC_DIR}/gui/helpers
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(chessClubGui PRIVATE Qt6::Widgets)
