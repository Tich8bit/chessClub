#include "matchprotocol.h"

#include <QPageSize>
#include <QPdfWriter>
#include <QString>
#include <QTextDocument>

#include <filesystem>
#include <format>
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

    using enum MatchResult::Result;
    std::string base;
    switch (res.getResult()) {
    case WhiteWin:
        base = "Победа белых";
        break;
    case BlackWin:
        base = "Победа чёрных";
        break;
    case Draw:
        base = "Ничья";
        break;
    default:
        base = res.toDetailedString();
        break;
    }

    if (const std::string reason = res.reasonToString(); !reason.empty()) {
        base += std::format(" ({})", reason);
    }
    return base;
}

std::string formatTournamentLine(const chessClub &club, const Match &match)
{
    const int tid = match.getTournamentId();
    if (tid <= 0) {
        return "Вне турнира";
    }

    auto tournament = club.findEventById(tid);
    if (!tournament) {
        return std::format("Турнир #{}", tid);
    }

    using enum Tournament::TimeControl;
    std::string ctrl = "Рапид";
    switch (tournament->getTimeControl()) {
    case Blitz:
        ctrl = "Блиц";
        break;
    case Rapid:
        ctrl = "Рапид";
        break;
    case Classic:
        ctrl = "Классика";
        break;
    }

    return std::format("{} (ID {}, контроль: {})", tournament->getTitle(), tid, ctrl);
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

QString buildProtocolHtml(const chessClub &club, const Match &match)
{
    const QString clubName = QString::fromStdString(std::string(club.getName())).toHtmlEscaped();
    const QString dateStr = QString::fromStdString(match.getDate().toString()).toHtmlEscaped();
    const QString formatStr = QString::fromStdString(formatTournamentLine(club, match)).toHtmlEscaped();
    const QString whiteStr = QString::fromStdString(formatPlayerLine(match.getWhitePlayer(), "Белые")).toHtmlEscaped();
    const QString blackStr = QString::fromStdString(formatPlayerLine(match.getBlackPlayer(), "Чёрные")).toHtmlEscaped();
    const QString resultStr = QString::fromStdString(formatResultSummary(match.getResult())).toHtmlEscaped();

    QString movesHtml;
    if (!match.hasGame() || !match.game()) {
        movesHtml = QStringLiteral("<p>История ходов отсутствует.</p>");
    } else {
        const std::vector<std::string> moves = match.game()->history();
        if (moves.empty()) {
            movesHtml = QStringLiteral("<p>Ходов пока нет.</p>");
        } else {
            movesHtml += QStringLiteral(
                "<table border='1' cellspacing='0' cellpadding='6' style='width:100%; border-collapse:collapse;'>"
                "<tr><th>№</th><th>Белые</th><th>Чёрные</th></tr>");
            for (size_t i = 0; i < moves.size(); i += 2) {
                const size_t moveNum = (i / 2) + 1;
                const QString wMove = QString::fromStdString(moves[i]).toHtmlEscaped();
                const QString bMove = (i + 1 < moves.size())
                    ? QString::fromStdString(moves[i + 1]).toHtmlEscaped()
                    : QStringLiteral("—");
                movesHtml += QStringLiteral("<tr><td>%1</td><td>%2</td><td>%3</td></tr>")
                                 .arg(moveNum)
                                 .arg(wMove, bMove);
            }
            movesHtml += QStringLiteral("</table>");
        }
    }

    return QStringLiteral(
        "<html><body style='font-family: Arial, sans-serif; color: #1a1a1a;'>"
        "<h2>Протокол партии #%1</h2>"
        "<p><b>Клуб:</b> %2<br>"
        "<b>Дата и время:</b> %3<br>"
        "<b>Формат:</b> %4<br>"
        "%5<br>"
        "%6<br>"
        "<b>Итог:</b> %7</p>"
        "<hr>"
        "<h3>Ходы партии</h3>"
        "%8"
        "</body></html>")
        .arg(match.getId())
        .arg(clubName, dateStr, formatStr, whiteStr, blackStr, resultStr, movesHtml);
}

} // namespace

namespace match_protocol {

std::string buildProtocolText(const chessClub &club, const Match &match)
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
    auto dir = fs::path("protocols");
    return (dir / std::format("match_{}.pdf", matchId)).string();
}

std::string saveMatchProtocol(const chessClub &club, const Match &match, const std::string &customPath)
{
    const std::string targetStr = customPath.empty() ? defaultProtocolFilePath(match.getId()) : customPath;
    const fs::path targetPath(targetStr);

    if (targetPath.has_parent_path() && !targetPath.parent_path().empty()) {
        fs::create_directories(targetPath.parent_path());
    }

    QPdfWriter writer(QString::fromStdString(targetPath.string()));
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setResolution(300);

    QTextDocument doc;
    doc.setHtml(buildProtocolHtml(club, match));
    doc.print(&writer);

    if (!fs::exists(targetPath) || fs::file_size(targetPath) == 0) {
        throw ChessException("Не удалось сохранить PDF-протокол: " + targetPath.string());
    }

    return targetPath.string();
}

}