#include "files.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <format>
#include <fstream>
#include <iomanip>
#include <istream>
#include <memory>
#include <ostream>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "chessGame.h"
#include "exceptions/exception.h"
#include "matchResult.h"
#include "models/tournament/swissSystem.h"
#include "player.h"
#include "tournament.h"
#include "tournamentDraw.h"
#include "tournamentSystem.h"

namespace {

template <typename Enum>
constexpr auto toUnderlying(Enum value) noexcept
{
#if defined(__cpp_lib_to_underlying) && __cpp_lib_to_underlying >= 202102L
    return std::to_underlying(value);
#else
    return static_cast<std::underlying_type_t<Enum>>(value);
#endif
}

std::string formatMatchContext(int prevMatchId)
{
    if (prevMatchId >= 0) {
        return std::format(" (после партии ID={})", prevMatchId);
    }
    return " (в начале блока партий)";
}

int parseMatchId(std::ifstream& ifs,
                 const std::string& firstToken,
                 std::string_view prefixMatch,
                 const std::string& afterInfo)
{
    if (firstToken == prefixMatch || firstToken == "MATCH") {
        int id = -1;
        if (!(ifs >> id)) {
            throw InvalidDataException(std::format("ошибка чтения ID партии после префикса{}", afterInfo));
        }
        return id;
    }

    try {
        return std::stoi(firstToken);
    } catch (...) {
        throw InvalidDataException(
            std::format("ожидался префикс или ID партии, получено '{}'{}", firstToken, afterInfo));
    }
}

DateTime parseMatchDate(const std::string& dateStr, int id)
{
    int d = 0;
    int m = 0;
    int y = 0;
    int h = 0;
    int min = 0;
    int s = 0;
    char dot1 = '\0';
    char dot2 = '\0';

    if (std::stringstream ss(dateStr); ss >> d >> dot1 >> m >> dot2 >> y) {
        if (ss >> h) {
            char colon1 = '\0';
            char colon2 = '\0';
            ss >> colon1 >> min >> colon2 >> s;
        }
        return DateTime(d, m, y, h, min, s);
    }

    throw InvalidDataException(std::format("неверный формат даты в файле: {} (партия ID={})", dateStr, id));
}

std::vector<std::string> parseMovesLine(std::ifstream& ifs, int id, const std::string& afterInfo)
{
    if (std::size_t declaredMovesCount = 0; !(ifs >> declaredMovesCount)) {
        throw InvalidDataException(std::format("ошибка чтения количества ходов партии ID={}{}", id, afterInfo));
    }

    std::string tailLine;
    std::getline(ifs, tailLine);
    std::istringstream tailStream(tailLine);
    std::vector<std::string> moves;
    std::string uci;
    while (tailStream >> uci) {
        moves.push_back(uci);
    }
    return moves;
}

bool hasParticipant(const std::shared_ptr<Tournament>& tournament, int participantId)
{
    if (!tournament) {
        return false;
    }
    return std::ranges::any_of(tournament->getParticipants(), [participantId](const auto& p) {
        return p && p->getId() == participantId;
    });
}

void loadTournamentParticipants(std::ifstream& ifs,
                                const chessClub& club,
                                const std::shared_ptr<Tournament>& tournament)
{
    std::size_t participantsCount = 0;
    if (!(ifs >> participantsCount)) {
        throw InvalidDataException("ошибка чтения участников турнира");
    }

    for (std::size_t i = 0; i < participantsCount; ++i) {
        int participantId = 0;
        if (!(ifs >> participantId)) {
            throw InvalidDataException("ошибка чтения участника турнира");
        }
        auto player = club.findPlayerById(participantId);
        if (player && !hasParticipant(tournament, participantId)) {
            *tournament += player;
        }
    }
}

struct TournamentTailOptions {
    int archived = 0;
    bool hasSwissConfig = false;
    int swissRounds = 5;
    bool swissAvoidRematches = true;
};

TournamentTailOptions parseTournamentTailOptions(std::ifstream& ifs, int sysId, bool withArchive)
{
    TournamentTailOptions opts;
    if (!withArchive) {
        return opts;
    }

    std::string lineTail;
    std::getline(ifs, lineTail);
    std::istringstream iss(lineTail);
    std::vector<int> tokens;
    int tok = 0;
    while (iss >> tok) {
        tokens.push_back(tok);
    }

    if (tokens.size() >= 3 && sysId == 1) {
        opts.hasSwissConfig = true;
        opts.swissRounds = std::max(1, tokens[0]);
        opts.swissAvoidRematches = (tokens[1] != 0);
        opts.archived = tokens.back();
    } else if (!tokens.empty()) {
        opts.archived = tokens.back();
    }

    return opts;
}

void skipUtf8BomIfPresent(std::istream& is)
{
    if (std::array<unsigned char, 3> bom{0, 0, 0};
        is.read(reinterpret_cast<char*>(bom.data()), static_cast<std::streamsize>(bom.size()))) {
        if (const bool isUtf8Bom = (bom[0] == 0xEF && bom[1] == 0xBB && bom[2] == 0xBF); !isUtf8Bom) {
            is.clear();
            is.seekg(0);
        }
        return;
    }
    is.clear();
    is.seekg(0);
}

} // namespace

std::string StorageManager::eloSidecarPath(const std::string& filename)
{
    return filename + ".elo";
}

void StorageManager::saveEloHistory(std::ostream& ofs)
{
    const auto& history = tournament_draw::allTournamentEloHistory();
    std::size_t entryCount = 0;
    for (auto tIt = history.constBegin(); tIt != history.constEnd(); ++tIt) {
        entryCount += static_cast<std::size_t>(tIt.value().size());
    }

    ofs << ELO_HEADER << "\n";
    ofs << entryCount << "\n";

    for (auto tIt = history.constBegin(); tIt != history.constEnd(); ++tIt) {
        const int tournamentId = tIt.key();
        const auto& playerMap = tIt.value();
        for (auto pIt = playerMap.constBegin(); pIt != playerMap.constEnd(); ++pIt) {
            const int playerId = pIt.key();
            const auto& entry = pIt.value();
            ofs << PREFIX_ELO << " " << tournamentId << " " << playerId << " "
                << entry.beforeRating << " " << entry.afterRating << " " << entry.delta << "\n";
        }
    }
}

void StorageManager::saveEloHistory(const std::string& filename)
{
    const std::string eloPath = eloSidecarPath(filename);
    std::ofstream ofs(eloPath);
    if (!ofs.is_open()) {
        throw InvalidOperationException("не удалось открыть файл истории ELO для сохранения");
    }
    saveEloHistory(ofs);
}

void StorageManager::loadEloHistoryFromStream(std::istream& is)
{
    std::string firstToken;
    if (!(is >> firstToken)) {
        return;
    }

    std::size_t entryCount = 0;
    if (firstToken == ELO_HEADER) {
        if (!(is >> entryCount)) {
            throw InvalidDataException("ошибка чтения количества записей истории ELO");
        }
    } else {
        try {
            entryCount = static_cast<std::size_t>(std::stoull(firstToken));
        } catch (...) {
            throw InvalidDataException("неверный заголовок файла истории ELO");
        }
    }

    for (std::size_t i = 0; i < entryCount; ++i) {
        std::string prefix;
        int tournamentId = 0;
        int playerId = 0;
        int beforeRating = 0;
        int afterRating = 0;
        int delta = 0;

        if (!(is >> prefix >> tournamentId >> playerId >> beforeRating >> afterRating >> delta)) {
            throw InvalidDataException("ошибка чтения записи истории ELO");
        }
        if (prefix != PREFIX_ELO) {
            throw InvalidDataException("неверный префикс записи истории ELO: " + prefix);
        }

        tournament_draw::setTournamentEloEntry(
            tournamentId,
            playerId,
            tournament_draw::TournamentEloEntry{beforeRating, afterRating, delta});
    }

    if (is.bad()) {
        throw InvalidDataException("файл истории ELO повреждён");
    }
}

void StorageManager::loadEloHistory(const std::string& filename)
{
    const std::string eloPath = eloSidecarPath(filename);
    std::ifstream ifs(eloPath, std::ios::binary);
    if (!ifs.is_open()) {
        return;
    }

    skipUtf8BomIfPresent(ifs);
    loadEloHistoryFromStream(ifs);
}

void StorageManager::saveState(const std::string& filename, const chessClub& club)
{
    std::ofstream ofs(filename);
    if (!ofs.is_open()) {
        throw InvalidOperationException("не удалось открыть файл для сохранения");
    }

    ofs << HEADER << "\n";
    savePlayers(ofs, club);
    saveEvents(ofs, club);
    saveMatches(ofs, club);
    saveEloHistory(ofs);
}

void StorageManager::savePlayers(std::ofstream& ofs, const chessClub& club)
{
    const auto& players = club.getPlayers();
    ofs << players.size() << "\n";

    for (const auto& p : players) {
        if (!p) {
            continue;
        }
        const std::string firstName(p->getFirstName());
        const std::string lastName(p->getLastName());
        const std::string middleName(p->getMiddleName());

        ofs << PREFIX_PLAYER << " " << p->getId() << " " << std::quoted(lastName) << " "
            << std::quoted(firstName) << " " << std::quoted(middleName) << " "
            << p->getRatings().getClassical() << " " << p->getRatings().getRapid() << " "
            << p->getRatings().getBlitz() << " " << p->getWins() << " " << p->getDraws() << " "
            << p->getLosses() << " " << (p->isArchived() ? 1 : 0) << "\n";
    }
}

void StorageManager::saveEvents(std::ofstream& ofs, const chessClub& club)
{
    const auto& events = club.getEvents();
    ofs << events.size() << "\n";

    for (const auto& t : events) {
        if (!t) {
            continue;
        }
        const std::string title(t->getTitle());
        const int sysTypeId = t->getSystem() ? t->getSystem()->getTypeId() : 0;

        ofs << PREFIX_TOURNAMENT << " " << t->getId() << " " << std::quoted(title) << " "
            << toUnderlying(t->getTimeControl()) << " " << sysTypeId << " "
            << t->getMaxPlayers() << " " << t->getParticipants().size();

        for (const auto& participant : t->getParticipants()) {
            if (participant) {
                ofs << " " << participant->getId();
            }
        }
        if (sysTypeId == 1 && t->getSystem()) {
            if (const auto* sw = dynamic_cast<const SwissSystem*>(t->getSystem().get())) {
                ofs << " " << sw->roundsCount() << " " << (sw->avoidRematches() ? 1 : 0);
            }
        }
        ofs << " " << (t->isArchived() ? 1 : 0) << "\n";
    }
}

void StorageManager::saveMatches(std::ofstream& ofs, const chessClub& club)
{
    const auto& matches = club.getMatches();
    ofs << matches.size() << "\n";

    for (const auto& m : matches) {
        if (!m || !m->getWhitePlayer() || !m->getBlackPlayer()) {
            continue;
        }
        std::vector<std::string> moves;
        if (m->hasGame() && m->game()) {
            moves = m->game()->history();
        }

        ofs << PREFIX_MATCH << " " << m->getId() << " " << m->getWhitePlayer()->getId() << " "
            << m->getBlackPlayer()->getId() << " " << std::quoted(m->getDate().toString()) << " "
            << toUnderlying(m->getResult().getResult()) << " "
            << toUnderlying(m->getResult().getReason()) << " "
            << m->getTournamentId() << " " << (m->isArchived() ? 1 : 0) << " " << moves.size();

        for (const auto& uci : moves) {
            ofs << " " << uci;
        }
        ofs << "\n";
    }
}

void StorageManager::loadEloSection(std::ifstream& ifs, const std::string& filename)
{
    tournament_draw::clearEloHistory();

    if (std::string eloMarker; !(ifs >> eloMarker) || eloMarker != ELO_HEADER) {
        loadEloHistory(filename);
        return;
    }

    std::size_t entryCount = 0;
    if (!(ifs >> entryCount)) {
        throw InvalidDataException("ошибка чтения количества записей истории ELO");
    }

    for (std::size_t i = 0; i < entryCount; ++i) {
        std::string prefix;
        int tournamentId = 0;
        int playerId = 0;
        int beforeRating = 0;
        int afterRating = 0;
        int delta = 0;
        if (!(ifs >> prefix >> tournamentId >> playerId >> beforeRating >> afterRating >> delta)) {
            throw InvalidDataException("ошибка чтения записи истории ELO");
        }
        if (prefix != PREFIX_ELO) {
            throw InvalidDataException("неверный префикс записи истории ELO: " + prefix);
        }
        tournament_draw::setTournamentEloEntry(
            tournamentId,
            playerId,
            tournament_draw::TournamentEloEntry{beforeRating, afterRating, delta});
    }
}

void StorageManager::loadState(const std::string& filename, chessClub& club)
{
    std::ifstream ifs(filename, std::ios::binary);
    if (!ifs.is_open()) {
        throw InvalidOperationException("не удалось открыть файл для загрузки");
    }

    skipUtf8BomIfPresent(ifs);

    std::string header;
    ifs >> header;

    const bool withMoves = (header == "CHESSDB4");
    const bool withArchive = withMoves || (header == "CHESSDB3");
    const bool withExtras = withArchive || (header == "CHESSDB2");
    if (!withExtras) {
        ifs.clear();
        ifs.seekg(0);
    }

    int playersCount = 0;
    ifs >> playersCount;
    for (int i = 0; i < playersCount; ++i) {
        std::string prefix;
        ifs >> prefix;
        if (prefix != PREFIX_PLAYER) {
            throw InvalidDataException("неверный префикс участника: " + prefix);
        }
        loadPlayer(ifs, club, withArchive);
    }

    int eventsCount = 0;
    ifs >> eventsCount;
    for (int i = 0; i < eventsCount; ++i) {
        std::string prefix;
        ifs >> prefix;
        if (prefix != PREFIX_TOURNAMENT) {
            throw InvalidDataException("неверный префикс события: " + prefix);
        }
        loadTournament(ifs, club, withExtras, withArchive);
    }

    int matchesCount = 0;
    ifs >> matchesCount;
    int lastMatchId = -1;
    for (int i = 0; i < matchesCount; ++i) {
        lastMatchId = loadMatch(ifs, club, withExtras, withMoves, withArchive, lastMatchId);
    }

    if (ifs.bad()) {
        throw InvalidDataException("файл повреждён: ошибка чтения файла");
    }

    club.renumberIds();
    club.recalculateStatistics();
    loadEloSection(ifs, filename);
}

void StorageManager::loadPlayer(std::ifstream& ifs, chessClub& club, bool withArchive)
{
    int id = 0;
    int classical = 0;
    int rapid = 0;
    int blitz = 0;
    int wins = 0;
    int draws = 0;
    int losses = 0;
    std::string lastName;
    std::string firstName;
    std::string middleName;

    if (!(ifs >> id >> std::quoted(lastName) >> std::quoted(firstName) >> std::quoted(middleName)
              >> classical >> rapid >> blitz >> wins >> draws >> losses)) {
        throw InvalidDataException("ошибка чтения данных игрока");
    }

    int archived = 0;
    if (withArchive && !(ifs >> archived)) {
        throw InvalidDataException("ошибка чтения флага архива игрока");
    }

    auto player = std::make_shared<Player>(
        id,
        Player::PlayerName{firstName, lastName, middleName},
        Ratings(classical, rapid, blitz),
        Player::MatchRecord{wins, draws, losses});
    player->setArchived(archived != 0);
    club.addPlayer(player);
}

void StorageManager::loadTournament(std::ifstream& ifs,
                                    chessClub& club,
                                    bool withParticipants,
                                    bool withArchive)
{
    int id = 0;
    int tc = 0;
    int sysId = 0;
    int maxPlayers = 0;
    std::string title;

    if (!(ifs >> id >> std::quoted(title) >> tc >> sysId >> maxPlayers)) {
        throw InvalidDataException("ошибка чтения турнира");
    }

    std::vector<int> participantIds;
    if (withParticipants) {
        std::size_t participantsCount = 0;
        if (!(ifs >> participantsCount)) {
            throw InvalidDataException("ошибка чтения участников турнира");
        }
        participantIds.reserve(participantsCount);
        for (std::size_t i = 0; i < participantsCount; ++i) {
            int participantId = 0;
            if (!(ifs >> participantId)) {
                throw InvalidDataException("ошибка чтения участника турнира");
            }
            participantIds.push_back(participantId);
        }
    }

    const TournamentTailOptions tail = parseTournamentTailOptions(ifs, sysId, withArchive);

    auto system = (tail.hasSwissConfig && sysId == 1)
        ? std::make_shared<SwissSystem>(tail.swissRounds, tail.swissAvoidRematches)
        : TournamentSystem::createFromId(sysId);

    auto tournament = std::make_shared<Tournament>(
        id, title, static_cast<Tournament::TimeControl>(tc), system, maxPlayers);

    for (int participantId : participantIds) {
        auto player = club.findPlayerById(participantId);
        if (player && !hasParticipant(tournament, participantId)) {
            *tournament += player;
        }
    }

    tournament->setArchived(tail.archived != 0);
    club.addEvent(tournament);
}

int StorageManager::loadMatch(std::ifstream& ifs,
                              chessClub& club,
                              bool withTournamentId,
                              bool withMoves,
                              bool withArchive,
                              int prevMatchId)
{
    const std::string afterInfo = formatMatchContext(prevMatchId);

    std::string firstToken;
    if (!(ifs >> firstToken)) {
        throw InvalidDataException(std::format("ошибка чтения партии: нет токена{}", afterInfo));
    }

    const int id = parseMatchId(ifs, firstToken, PREFIX_MATCH, afterInfo);

    std::string dateStr;
    int whiteId = -1;
    int blackId = -1;
    int resultInt = 0;
    if (!(ifs >> whiteId >> blackId >> std::quoted(dateStr) >> resultInt)) {
        throw InvalidDataException(std::format("ошибка чтения полей партии ID={}{}", id, afterInfo));
    }

    int reasonInt = 0;
    if (withMoves && !(ifs >> reasonInt)) {
        throw InvalidDataException(std::format("ошибка чтения причины завершения партии ID={}{}", id, afterInfo));
    }

    int tournamentId = -1;
    if (withTournamentId && !(ifs >> tournamentId)) {
        throw InvalidDataException(std::format("ошибка чтения турнира партии ID={}{}", id, afterInfo));
    }

    int archived = 0;
    if (withArchive && !(ifs >> archived)) {
        throw InvalidDataException(std::format("ошибка чтения флага архива партии ID={}{}", id, afterInfo));
    }

    std::vector<std::string> moves;
    if (withMoves) {
        moves = parseMovesLine(ifs, id, afterInfo);
    }

    const DateTime date = parseMatchDate(dateStr, id);

    auto white = club.findPlayerById(whiteId);
    auto black = club.findPlayerById(blackId);

    if (!white || !black) {
        throw RelationException(std::format("участник не является игроком (партия ID={})", id));
    }

    auto match = std::make_shared<Match>(id, white, black, date);
    match->setResult(
        static_cast<MatchResult::Result>(resultInt),
        withMoves ? static_cast<MatchResult::Reason>(reasonInt) : MatchResult::Reason::None);
    match->setTournamentId(tournamentId);
    match->setArchived(archived != 0);

    if (withMoves && !moves.empty()) {
        auto game = std::make_shared<ChessGame>();
        match->setGame(game->replay(moves) ? game : nullptr);
    } else {
        match->setGame(std::make_shared<ChessGame>());
    }

    club.addMatch(match);

    if (tournamentId > 0) {
        if (auto tournament = club.findEventById(tournamentId)) {
            *tournament += match;
        }
    }

    return id;
}

void StorageManager::generateReport(const std::string& reportFilename, const chessClub& club)
{
    std::ofstream ofs(reportFilename);
    if (!ofs.is_open()) {
        throw InvalidOperationException("не удалось открыть файл для отчёта");
    }

    ofs << "ОТЧЁТ О СОСТОЯНИИ ШАХМАТНОГО КЛУБА\n";
    ofs << "==================================\n\n";

    reportPlayers(ofs, club);
    reportEvents(ofs, club);
    reportMatches(ofs, club);
    reportStandings(ofs, club);
}

void StorageManager::reportPlayers(std::ofstream& ofs, const chessClub& club)
{
    const auto& players = club.getPlayers();
    ofs << "УЧАСТНИКИ (" << players.size() << "):\n";

    for (const auto& p : players) {
        if (!p) {
            continue;
        }
        ofs << "  - [" << p->getRole() << "] " << p->getFullName()
            << " | ID: " << p->getId()
            << " | Статус: " << p->getStatusText()
            << " | " << p->getRatings()
            << " | В/Н/П: " << p->getWins() << "/" << p->getDraws() << "/" << p->getLosses()
            << " | Очки: " << p->getScore() << "\n";
    }
    ofs << "\n";
}

void StorageManager::reportEvents(std::ofstream& ofs, const chessClub& club)
{
    const auto& events = club.getEvents();
    ofs << "СОБЫТИЯ (" << events.size() << "):\n";

    for (const auto& t : events) {
        if (!t) {
            continue;
        }
        const std::string sysName = t->getSystem() ? t->getSystem()->getName() : std::string("—");
        ofs << "  - [" << t->getType() << "] " << t->getTitle() << " | ID: " << t->getId() << "\n";
        ofs << "      Система: " << sysName
            << " | Участников: " << t->getParticipants().size() << "/" << t->getMaxPlayers()
            << " | Партий: " << t->getMatches().size() << "\n";
    }
    ofs << "\n";
}

void StorageManager::reportMatches(std::ofstream& ofs, const chessClub& club)
{
    const auto& matches = club.getMatches();
    ofs << "ПАРТИИ (" << matches.size() << "):\n";

    for (const auto& m : matches) {
        if (!m || !m->getWhitePlayer() || !m->getBlackPlayer()) {
            continue;
        }
        ofs << "  - " << m->getWhitePlayer()->getFullName()
            << " vs " << m->getBlackPlayer()->getFullName()
            << " | Дата: " << m->getDate()
            << " | Результат: " << m->getResult() << "\n";
    }
    ofs << "\n";
}

void StorageManager::reportStandings(std::ofstream& ofs, const chessClub& club)
{
    for (const auto& tournament : club.getEvents()) {
        if (!tournament) {
            continue;
        }

        ofs << "ТУРНИРНАЯ ТАБЛИЦА: " << tournament->getTitle() << "\n";
        const auto standings = tournament->getStandings(true);

        if (standings.empty()) {
            ofs << "  (нет участников)\n\n";
            continue;
        }

        for (std::size_t i = 0; i < standings.size(); ++i) {
            const auto& row = standings[i];
            if (!row.player) {
                continue;
            }
            ofs << "  " << (i + 1) << ". " << row.player->getFullName()
                << " | Очки: " << row.points
                << " | В/Н/П: " << row.wins << "/" << row.draws << "/" << row.losses << "\n";
        }
        ofs << "\n";
    }
}

void StorageManager::logAction(const std::string& logFilename, const std::string& action)
{
    std::ofstream ofs(logFilename, std::ios::app);
    if (!ofs.is_open()) {
        throw InvalidOperationException("не удалось открыть лог-файл");
    }

    const auto now = std::chrono::system_clock::now();
    const auto localNow = std::chrono::floor<std::chrono::seconds>(
        std::chrono::current_zone()->to_local(now));
    const std::string timestamp = std::format("{:%F %T}", localNow);

    ofs << "[" << timestamp << "] " << action << "\n";
}
