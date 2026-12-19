cmake_minimum_required(VERSION 3.16)
project(chessClub LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

set(CORE_DIR ${CMAKE_CURRENT_SOURCE_DIR})
set(GUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/gui)

set(CLUB_SOURCES
    ${CORE_DIR}/cppFolder/models/chess/chessboard.cpp
    ${CORE_DIR}/cppFolder/models/chess/chessgame.cpp
    ${CORE_DIR}/cppFolder/models/chess/chessmove.cpp
    ${CORE_DIR}/cppFolder/models/chess/chesspiece.cpp

    ${CORE_DIR}/cppFolder/models/club/dateTime.cpp
    ${CORE_DIR}/cppFolder/models/club/match.cpp
    ${CORE_DIR}/cppFolder/models/club/matchResult.cpp
    ${CORE_DIR}/cppFolder/models/club/player.cpp
    ${CORE_DIR}/cppFolder/models/club/ratings.cpp

    ${CORE_DIR}/cppFolder/models/tournament/knockoutSystem.cpp
    ${CORE_DIR}/cppFolder/models/tournament/roundRobinSystem.cpp
    ${CORE_DIR}/cppFolder/models/tournament/swissSystem.cpp
    ${CORE_DIR}/cppFolder/models/tournament/tournament.cpp
    ${CORE_DIR}/cppFolder/models/tournament/tournamentSystem.cpp

    ${CORE_DIR}/cppFolder/services/analytics/analytics.cpp
    ${CORE_DIR}/cppFolder/services/club/chessClub.cpp
    ${CORE_DIR}/cppFolder/services/club/clubMatchService.cpp
    ${CORE_DIR}/cppFolder/services/club/clubTournamentService.cpp
    ${CORE_DIR}/cppFolder/services/storage/files.cpp

    ${CORE_DIR}/cppFolder/common/elo.cpp
)

set(GUI_SOURCES
    ${GUI_DIR}/cppFolder/app/main.cpp
    ${GUI_DIR}/cppFolder/app/mainwindow.cpp

    ${GUI_DIR}/cppFolder/pages/mainWindowCalendar.cpp
    ${GUI_DIR}/cppFolder/pages/mainWindowExtraTabs.cpp
    ${GUI_DIR}/cppFolder/pages/mainWindowMatches.cpp
    ${GUI_DIR}/cppFolder/pages/mainWindowPlayers.cpp
    ${GUI_DIR}/cppFolder/pages/mainWindowTournaments.cpp
    ${GUI_DIR}/cppFolder/pages/mainWindowUiHelpers.cpp

    ${GUI_DIR}/cppFolder/dialogs/addPlayerDialog.cpp
    ${GUI_DIR}/cppFolder/dialogs/addTournamentDialog.cpp
    ${GUI_DIR}/cppFolder/dialogs/createMatchDialog.cpp
    ${GUI_DIR}/cppFolder/dialogs/gamedialog.cpp
    ${GUI_DIR}/cppFolder/dialogs/gameDialogHelpers.cpp
    ${GUI_DIR}/cppFolder/dialogs/gameDialogReplay.cpp
    ${GUI_DIR}/cppFolder/dialogs/resultDialog.cpp

    ${GUI_DIR}/cppFolder/widgets/chessboardwidget.cpp
    ${GUI_DIR}/cppFolder/widgets/chestablemodel.cpp

    ${GUI_DIR}/cppFolder/helpers/matchprotocol.cpp
    ${GUI_DIR}/cppFolder/helpers/schedulevalidator.cpp
    ${GUI_DIR}/cppFolder/helpers/tournamentDraw.cpp
)

set(GUI_HEADERS
    ${GUI_DIR}/hFolder/app/mainwindow.h

    ${GUI_DIR}/hFolder/pages/mainWindowCalendar.h
    ${GUI_DIR}/hFolder/pages/mainWindowExtraTabs.h
    ${GUI_DIR}/hFolder/pages/mainWindowMatches.h
    ${GUI_DIR}/hFolder/pages/mainWindowPlayers.h
    ${GUI_DIR}/hFolder/pages/mainWindowTournaments.h
    ${GUI_DIR}/hFolder/pages/mainWindowUiHelpers.h

    ${GUI_DIR}/hFolder/dialogs/addPlayerDialog.h
    ${GUI_DIR}/hFolder/dialogs/addTournamentDialog.h
    ${GUI_DIR}/hFolder/dialogs/createMatchDialog.h
    ${GUI_DIR}/hFolder/dialogs/gamedialog.h
    ${GUI_DIR}/hFolder/dialogs/gameDialogHelpers.h
    ${GUI_DIR}/hFolder/dialogs/gameDialogReplay.h
    ${GUI_DIR}/hFolder/dialogs/resultDialog.h

    ${GUI_DIR}/hFolder/widgets/chessboardwidget.h
    ${GUI_DIR}/hFolder/widgets/chestablemodel.h

    ${GUI_DIR}/hFolder/helpers/matchprotocol.h
    ${GUI_DIR}/hFolder/helpers/schedulevalidator.h
    ${GUI_DIR}/hFolder/helpers/tournamentDraw.h
)

add_executable(chessClubGui
    ${CLUB_SOURCES}
    ${GUI_SOURCES}
    ${GUI_HEADERS}
)

target_include_directories(chessClubGui PRIVATE
    ${CORE_DIR}/hFolder
    ${CORE_DIR}/hFolder/common
    ${CORE_DIR}/hFolder/exceptions
    ${CORE_DIR}/hFolder/models/chess
    ${CORE_DIR}/hFolder/models/club
    ${CORE_DIR}/hFolder/models/tournament
    ${CORE_DIR}/hFolder/services/analytics
    ${CORE_DIR}/hFolder/services/club
    ${CORE_DIR}/hFolder/services/storage

    ${GUI_DIR}/hFolder
    ${GUI_DIR}/hFolder/app
    ${GUI_DIR}/hFolder/pages
    ${GUI_DIR}/hFolder/dialogs
    ${GUI_DIR}/hFolder/widgets
    ${GUI_DIR}/hFolder/helpers
    ${GUI_DIR}
    ${CORE_DIR}
)

target_link_libraries(chessClubGui PRIVATE Qt6::Widgets)
