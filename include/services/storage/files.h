#pragma once

#include <fstream>
#include <string>

#include "chessClub.h"
#include "collection.h"

class StorageManager {
public:
    static void saveState(const std::string& filename, const chessClub& club);
    static void loadState(const std::string& filename, chessClub& club);

    static void logAction(const std::string& logFilename, const std::string& action);

    static void generateReport(const std::string& reportFilename, const chessClub& club);

private:
    static std::string eloSidecarPath(const std::string& filename);
    static void saveEloHistory(std::ostream& ofs);
    static void saveEloHistory(const std::string& filename);
    static void loadEloHistoryFromStream(std::istream& is);
    static void loadEloHistory(const std::string& filename);

    static void savePlayers(std::ofstream& ofs, const chessClub& club);
    static void saveEvents(std::ofstream& ofs, const chessClub& club);
    static void saveMatches(std::ofstream& ofs, const chessClub& club);

    static void loadPlayer(std::ifstream& ifs, chessClub& club, bool withArchive);
    static void loadTournament(std::ifstream& ifs, chessClub& club, bool withParticipants, bool withArchive);
    static void loadEloSection(std::ifstream& ifs, const std::string& filename);
    static int loadMatch(std::ifstream& ifs, chessClub& club, bool withTournamentId, bool withMoves, bool withArchive, int prevMatchId);

    static void reportPlayers(std::ofstream& ofs, const chessClub& club);
    static void reportEvents(std::ofstream& ofs, const chessClub& club);
    static void reportMatches(std::ofstream& ofs, const chessClub& club);
    static void reportStandings(std::ofstream& ofs, const chessClub& club);

    static constexpr const char* HEADER = "CHESSDB4";
    static constexpr const char* ELO_HEADER = "CHESSELO1";
    static constexpr const char* PREFIX_ELO        = "ELO";
    static constexpr const char* PREFIX_PLAYER     = "PLR";
    static constexpr const char* PREFIX_TOURNAMENT = "TRN";
    static constexpr const char* PREFIX_MATCH      = "MTC";
};
