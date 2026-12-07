#include "matchprotocol.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

#include "chessClub.h"
#include "chessgame.h"
#include "exceptions/exception.h"
#include "match.h"
#include "matchResult.h"
#include "player.h"
#include "tournament.h"

namespace fs = std::filesystem;

namespace {

std::string formatPlayerLine(const std::shared_ptr<Player> &player, const char *sideLabel)
{
    std::ostringstream out;
    out << sideLabel << ": ";
    if (!player) {
        out << "—";
        return out.str();
    }
    out << player->getFullName()
        << " (ID " << player->getId()
        << ", рейтинг: классика " << player->getRatings().getClassical()
        << " / рапид " << player->getRatings().getRapid()
        << " / блиц " << player->getRatings().getBlitz() << ")";
    if (player->isArchived()) {
        out << " [архив]";
    }
    return out.str();
}

std::string formatResultSummary(const MatchResult &res)
{
    if (!res.isPlayed()) {
        return "Не сыграна";
    }
    std::string base;
    switch (res.getResult()) {
    case MatchResult::Result::WhiteWin:
        base = "Победа белых";
        break;
    case MatchResult::Result::BlackWin:
        base = "Победа чёрных";
        break;
    case MatchResult::Result::Draw:
        base = "Ничья";
        break;
    default:
        base = res.toDetailedString();
        break;
    }
    const std::string reason = res.reasonToString();
    if (!reason.empty()) {
        base += " (" + reason + ")";
    }
    return base;
}

std::string formatTournamentLine(const ChessClub &club, const Match &match)
{
    const int tid = match.getTournamentId();
    if (tid <= 0) {
        return "Вне турнира";
    }
    auto tournament = club.findTournamentById(tid);
    if (!tournament) {
        return "Турнир #" + std::to_string(tid);
    }
    std::string ctrl = "Рапид";
    switch (tournament->getTimeControl()) {
    case Tournament::TimeControl::Blitz:
        ctrl = "Блиц";
        break;
    case Tournament::TimeControl::Rapid:
        ctrl = "Рапид";
        break;
    case Tournament::TimeControl::Classic:
        ctrl = "Классика";
        break;
    }
    return std::string(tournament->getTitle())
        + " (ID " + std::to_string(tid) + ", контроль: " + ctrl + ")";
}

void appendMovesSection(std::ostringstream &out, const Match &match)
{
    out << "Ходы партии:\n";
    if (!match.hasGame() || !match.game()) {
        out << "  История ходов отсутствует.\n";
        return;
    }

    const std::vector<std::string> moves = match.game()->history();
    if (moves.empty()) {
        out << "  Ходов пока нет.\n";
        return;
    }

    for (size_t i = 0; i < moves.size(); i += 2) {
        const size_t moveNum = (i / 2) + 1;
        out << "  " << moveNum << ". " << moves[i];
        if (i + 1 < moves.size()) {
            out << "  " << moves[i + 1];
        }
        out << "\n";
    }
}

} // namespace

namespace match_protocol {

std::string buildProtocolText(const ChessClub &club, const Match &match)
{
    std::ostringstream out;
    out << "========================================\n";
    out << "ПРОТОКОЛ ПАРТИИ #" << match.getId() << "\n";
    out << "Клуб: " << club.getName() << "\n";
    out << "========================================\n";
    out << "Дата и время: " << match.getDate().toString() << "\n";
    out << "Формат: " << formatTournamentLine(club, match) << "\n";
    out << formatPlayerLine(match.getWhitePlayer(), "Белые") << "\n";
    out << formatPlayerLine(match.getBlackPlayer(), "Чёрные") << "\n";
    out << "Итог: " << formatResultSummary(match.getResult()) << "\n";
    out << "----------------------------------------\n";
    appendMovesSection(out, match);
    out << "========================================\n";
    return out.str();
}

std::string defaultProtocolFilePath(int matchId)
{
    const fs::path dir = fs::path("protocols");
    return (dir / ("match_" + std::to_string(matchId) + ".txt")).string();
}

std::string saveMatchProtocol(const ChessClub &club, const Match &match, const std::string &customPath)
{
    const std::string targetStr = customPath.empty() ? defaultProtocolFilePath(match.getId()) : customPath;
    const fs::path targetPath(targetStr);

    if (targetPath.has_parent_path() && !targetPath.parent_path().empty()) {
        fs::create_directories(targetPath.parent_path());
    }

    std::ofstream file(targetPath, std::ios::out | std::ios::trunc);
    if (!file.is_open()) {
        throw ChessException("Не удалось открыть файл протокола для записи: " + targetPath.string());
    }

    file << buildProtocolText(club, match);
    if (!file.good()) {
        throw ChessException("Ошибка записи в файл протокола: " + targetPath.string());
    }

    return targetPath.string();
}

} // namespace match_protocol