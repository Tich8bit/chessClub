#include "files.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <format>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "chessgame.h"
#include "coach.h"
#include "exceptions/exception.h"
#include "matchResult.h"
#include "player.h"
#include "tournament.h"
#include "tournamentSystem.h"
#include "trainingSession.h"

namespace {

template <typename Enum>
constexpr auto toUnderlying(Enum value) noexcept {
    return static_cast<std::underlying_type_t<Enum>>(value);
}

std::string formatMatchContext(int prevMatchId) {
    if (prevMatchId >= 0) {
        return std::format(" (после партии ID={})", prevMatchId);
    }
    return " (в начале блока партий)";
}

int parseMatchId(std::ifstream& ifs, const std::string& firstToken, const std::string& prefixMatch, const std::string& afterInfo) {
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
        throw InvalidDataException(std::format("ожидался префикс или ID партии, получено '{}'{}", firstToken, afterInfo));
    }
}

DateTime parseMatchDate(const std::string& dateStr, int id) {
    int d = 0;
    int m = 0;
    int y = 0;
    int h = 0;
    int min = 0;
    int s = 0;
    char dot1 = '\0';
    char dot2 = '\0';
    std::stringstream ss(dateStr);

    if (ss >> d >> dot1 >> m >> dot2 >> y) {
        if (ss >> h) {
            char colon1 = '\0';
            char colon2 = '\0';
            ss >> colon1 >> min >> colon2 >> s;
        }
        return DateTime(d, m, y, h, min, s);
    }

    throw InvalidDataException(std::format("неверный формат даты в файле: {} (партия ID={})", dateStr, id));
}

std::vector<std::string> parseMovesLine(std::ifstream& ifs, int id, const std::string& afterInfo) {
    std::size_t declaredMovesCount = 0;
    if (!(ifs >> declaredMovesCount)) {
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

} // namespace

void StorageManager::saveState(const std::string& filename, const ChessClub& club) {
    std::ofstream ofs(filename);
    if (!ofs.is_open()) throw InvalidOperationException("не удалось открыть файл для сохранения");

    ofs << HEADER << "\n";
    savePlayers(ofs, club);
    saveEvents(ofs, club);
    saveMatches(ofs, club);
}

void StorageManager::savePlayers(std::ofstream& ofs, const ChessClub& club) {
    const auto& players = club.getPlayers();
    ofs << players.size() << "\n";

    for (const auto& p : players) {
        auto firstName = std::string(p->getFirstName());
        auto lastName = std::string(p->getLastName());
        auto middleName = std::string(p->getMiddleName());

        if (auto coach = std::dynamic_pointer_cast<Coach>(p)) {
            const auto& specs = coach->getSpecializations();
            ofs << PREFIX_COACH << " " << coach->getId() << " " << std::quoted(lastName) << " "
                << std::quoted(firstName) << " " << std::quoted(middleName) << " "
                << p->getRatings().getClassical() << " " << p->getRatings().getRapid() << " "
                << p->getRatings().getBlitz() << " " << p->getWins() << " " << p->getDraws() << " "
                << p->getLosses() << " " << coach->getExperienceYears() << " "
                << specs.size();
            for (Coach::Discipline d : specs) {
                ofs << " " << toUnderlying(d);
            }
            ofs << " " << (p->isArchived() ? 1 : 0) << "\n";
        } else {
            ofs << PREFIX_PLAYER << " " << p->getId() << " " << std::quoted(lastName) << " "
                << std::quoted(firstName) << " " << std::quoted(middleName) << " "
                << p->getRatings().getClassical() << " " << p->getRatings().getRapid() << " "
                << p->getRatings().getBlitz() << " " << p->getWins() << " " << p->getDraws() << " "
                << p->getLosses() << " " << (p->isArchived() ? 1 : 0) << "\n";
        }
    }
}

void StorageManager::saveEvents(std::ofstream& ofs, const ChessClub& club) {
    const auto& events = club.getEvents();
    ofs << events.size() << "\n";

    for (const auto& e : events) {
        if (auto t = std::dynamic_pointer_cast<Tournament>(e)) {
            auto title = std::string(t->getTitle());
            ofs << PREFIX_TOURNAMENT << " " << t->getId() << " " << std::quoted(title) << " "
                << toUnderlying(t->getTimeControl()) << " " << t->getSystem()->getTypeId() << " "
                << t->getMaxPlayers() << " " << t->getParticipants().size();

            for (const auto& participant : t->getParticipants()) {
                ofs << " " << participant->getId();
            }
            ofs << " " << (t->isArchived() ? 1 : 0) << "\n";
        } else if (auto ts = std::dynamic_pointer_cast<TrainingSession>(e)) {
            auto title = std::string(ts->getTitle());
            auto topic = std::string(ts->getTopic());
            int coachId = -1;
            if (auto coach = ts->getCoach()) coachId = coach->getId();
            ofs << PREFIX_TRAINING << " " << ts->getId() << " " << std::quoted(title) << " "
                << std::quoted(topic) << " " << ts->getDurationMinutes() << " " << coachId << " "
                << (ts->isArchived() ? 1 : 0) << "\n";
        }
    }
}

void StorageManager::saveMatches(std::ofstream& ofs, const ChessClub& club) {
    const auto& matches = club.getMatches();
    ofs << matches.size() << "\n";

    for (const auto& m : matches) {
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

void StorageManager::loadState(const std::string& filename, ChessClub& club) {
    std::ifstream ifs(filename);
    if (!ifs.is_open()) throw InvalidOperationException("не удалось открыть файл для загрузки");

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
        if (prefix == PREFIX_PLAYER) loadPlayer(ifs, club, withArchive);
        else if (prefix == PREFIX_COACH) loadCoach(ifs, club, withArchive);
        else throw InvalidDataException("неверный префикс участника: " + prefix);
    }

    int eventsCount = 0;
    ifs >> eventsCount;
    for (int i = 0; i < eventsCount; ++i) {
        std::string prefix;
        ifs >> prefix;
        if (prefix == PREFIX_TOURNAMENT) loadTournament(ifs, club, withExtras, withArchive);
        else if (prefix == PREFIX_TRAINING) loadTraining(ifs, club, withArchive);
        else throw InvalidDataException("неверный префикс события: " + prefix);
    }

    int matchesCount = 0;
    ifs >> matchesCount;
    int lastMatchId = -1;
    for (int i = 0; i < matchesCount; ++i) {
        lastMatchId = loadMatch(ifs, club, withExtras, withMoves, withArchive, lastMatchId);
    }

    if (ifs.bad()) throw InvalidDataException("файл повреждён: ошибка чтения файла");

    club.renumberIds();
    club.recalculateStatistics();
}

void StorageManager::loadPlayer(std::ifstream& ifs, ChessClub& club, bool withArchive) {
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

    auto player = std::make_shared<Player>(id, firstName, lastName, middleName,
        Ratings(classical, rapid, blitz), wins, draws, losses);
    player->setArchived(archived != 0);
    club.addPlayer(player);
}

void StorageManager::loadCoach(std::ifstream& ifs, ChessClub& club, bool withArchive) {
    int id = 0;
    int classical = 0;
    int rapid = 0;
    int blitz = 0;
    int wins = 0;
    int draws = 0;
    int losses = 0;
    int experienceYears = 0;
    std::string lastName;
    std::string firstName;
    std::string middleName;

    if (!(ifs >> id >> std::quoted(lastName) >> std::quoted(firstName) >> std::quoted(middleName)
              >> classical >> rapid >> blitz >> wins >> draws >> losses
              >> experienceYears)) {
        throw InvalidDataException("ошибка чтения данных тренера");
    }

    std::size_t specCount = 0;
    if (!(ifs >> specCount)) {
        throw InvalidDataException("ошибка чтения числа специализаций тренера");
    }

    std::vector<Coach::Discipline> specs;
    specs.reserve(specCount);
    for (std::size_t i = 0; i < specCount; ++i) {
        int code = 0;
        if (!(ifs >> code)) {
            throw InvalidDataException("ошибка чтения специализации тренера");
        }
        if (code >= 0 && code <= 2) {
            specs.push_back(static_cast<Coach::Discipline>(code));
        }
    }

    int archived = 0;
    if (withArchive && !(ifs >> archived)) {
        throw InvalidDataException("ошибка чтения флага архива тренера");
    }

    auto coach = std::make_shared<Coach>(id, firstName, lastName, middleName,
        Ratings(classical, rapid, blitz), wins, draws, losses,
        experienceYears, specs);
    coach->setArchived(archived != 0);
    club.addPlayer(coach);
}

void StorageManager::loadTournament(std::ifstream& ifs, ChessClub& club, bool withParticipants, bool withArchive) {
    int id = 0;
    int tc = 0;
    int sysId = 0;
    int maxPlayers = 0;
    std::string title;

    if (!(ifs >> id >> std::quoted(title) >> tc >> sysId >> maxPlayers)) {
        throw InvalidDataException("ошибка чтения турнира");
    }

    auto system = TournamentSystem::createFromId(sysId);
    auto tournament = std::make_shared<Tournament>(id, title,
        static_cast<Tournament::TimeControl>(tc), system, maxPlayers);

    if (withParticipants) {
        std::size_t participantsCount = 0;
        if (!(ifs >> participantsCount)) {
            throw InvalidDataException("ошибка чтения участников турнира");
        }

        for (std::size_t i = 0; i < participantsCount; ++i) {
            int participantId = 0;
            if (!(ifs >> participantId)) {
                throw InvalidDataException("ошибка чтения участника турнира");
            }
            if (auto member = club.findPlayerById(participantId)) {
                try {
                    *tournament += member;
                } catch (const ChessException&) {
                    // Пропускаем участника, если он уже добавлен или не может участвовать в турнире
                }
            }
        }
    }

    int archived = 0;
    if (withArchive) {
        std::string lineTail;
        std::getline(ifs, lineTail);
        std::istringstream tailStream(lineTail);
        int val = 0;
        while (tailStream >> val) {
            archived = val;
        }
    }
    tournament->setArchived(archived != 0);

    club.addEvent(tournament);
}

void StorageManager::loadTraining(std::ifstream& ifs, ChessClub& club, bool withArchive) {
    int id = 0;
    int durationMinutes = 0;
    int coachId = -1;
    std::string title;
    std::string topic;

    if (!(ifs >> id >> std::quoted(title) >> std::quoted(topic) >> durationMinutes >> coachId)) {
        throw InvalidDataException("ошибка чтения тренировки");
    }

    std::shared_ptr<Coach> coach = nullptr;
    if (coachId != -1) {
        auto found = club.findPlayerById(coachId);
        if (!found) throw RelationException("тренер не найден");
        coach = std::dynamic_pointer_cast<Coach>(found);
        if (!coach) throw RelationException("участник не является тренером");
    }

    int archived = 0;
    if (withArchive) {
        std::string lineTail;
        std::getline(ifs, lineTail);
        std::istringstream tailStream(lineTail);
        int val = 0;
        while (tailStream >> val) {
            archived = val;
        }
    }

    auto training = std::make_shared<TrainingSession>(id, title, topic, durationMinutes, coach);
    training->setArchived(archived != 0);
    club.addEvent(training);
}

int StorageManager::loadMatch(std::ifstream& ifs, ChessClub& club, bool withTournamentId, bool withMoves, bool withArchive, int prevMatchId) {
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

    auto whiteMember = club.findPlayerById(whiteId);
    auto blackMember = club.findPlayerById(blackId);
    auto white = std::dynamic_pointer_cast<Player>(whiteMember);
    auto black = std::dynamic_pointer_cast<Player>(blackMember);

    if (!white || !black) {
        throw RelationException(std::format("участник не является игроком (партия ID={})", id));
    }

    auto match = std::make_shared<Match>(id, white, black, date);
    match->setResult(
        static_cast<MatchResult::Result>(resultInt),
        withMoves ? static_cast<MatchResult::Reason>(reasonInt) : MatchResult::Reason::None
    );
    match->setTournamentId(tournamentId);
    match->setArchived(archived != 0);

    if (withMoves && !moves.empty()) {
        auto game = std::make_shared<ChessGame>();
        if (game->replay(moves)) {
            match->setGame(game);
        } else {
            match->setGame(nullptr);
        }
    } else {
        match->setGame(std::make_shared<ChessGame>());
    }

    club.addMatch(match);

    if (tournamentId > 0) {
        if (auto tournament = club.findTournamentById(tournamentId)) {
            *tournament += match;
        }
    }

    return id;
}

void StorageManager::generateReport(const std::string& reportFilename, const ChessClub& club) {
    std::ofstream ofs(reportFilename);
    if (!ofs.is_open()) throw InvalidOperationException("не удалось открыть файл для отчёта");

    ofs << "ОТЧЁТ О СОСТОЯНИИ ШАХМАТНОГО КЛУБА\n";
    ofs << "==================================\n\n";

    reportPlayers(ofs, club);
    reportEvents(ofs, club);
    reportMatches(ofs, club);
    reportStandings(ofs, club);
    reportArchive(ofs, club);
}

void StorageManager::reportPlayers(std::ofstream& ofs, const ChessClub& club) {
    const auto& players = club.getPlayers();
    ofs << "УЧАСТНИКИ (" << players.size() << "):\n";

    for (const auto& p : players) {
        ofs << "  - [" << p->getRole() << "] " << p->getFullName()
            << " | ID: " << p->getId()
            << (p->isArchived() ? " | АРХИВ" : "")
            << " | " << p->getRatings()
            << " | В/Н/П: " << p->getWins() << "/" << p->getDraws() << "/" << p->getLosses()
            << " | Очки: " << p->getScore() << "\n";
    }
    ofs << "\n";
}

void StorageManager::reportEvents(std::ofstream& ofs, const ChessClub& club) {
    const auto& events = club.getEvents();
    ofs << "СОБЫТИЯ (" << events.size() << "):\n";

    for (const auto& e : events) {
        ofs << "  - [" << e->getType() << "] " << e->getTitle() << " | ID: " << e->getId()
            << (e->isArchived() ? " | АРХИВ" : "") << "\n";

        if (auto t = std::dynamic_pointer_cast<Tournament>(e)) {
            ofs << "      Система: " << t->getSystem()->getName()
                << " | Участников: " << t->getParticipants().size() << "/" << t->getMaxPlayers()
                << " | Партий: " << t->getMatches().size() << "\n";
        }
    }
    ofs << "\n";
}

void StorageManager::reportMatches(std::ofstream& ofs, const ChessClub& club) {
    const auto& matches = club.getMatches();
    ofs << "ПАРТИИ (" << matches.size() << "):\n";

    for (const auto& m : matches) {
        ofs << "  - " << m->getWhitePlayer()->getFullName()
            << " vs " << m->getBlackPlayer()->getFullName()
            << " | Дата: " << m->getDate()
            << " | Результат: " << m->getResult()
            << (m->isArchived() ? " | АРХИВ" : "") << "\n";
    }
    ofs << "\n";
}

void StorageManager::reportStandings(std::ofstream& ofs, const ChessClub& club) {
    for (const auto& e : club.getEvents()) {
        auto tournament = std::dynamic_pointer_cast<Tournament>(e);
        if (!tournament) continue;

        ofs << "ТУРНИРНАЯ ТАБЛИЦА: " << tournament->getTitle() << "\n";
        const auto standings = tournament->getStandings(true);

        if (standings.empty()) {
            ofs << "  (нет участников)\n\n";
            continue;
        }

        for (std::size_t i = 0; i < standings.size(); ++i) {
            const auto& row = standings[i];
            ofs << "  " << (i + 1) << ". " << row.player->getFullName()
                << " | Очки: " << row.points
                << " | В/Н/П: " << row.wins << "/" << row.draws << "/" << row.losses << "\n";
        }
        ofs << "\n";
    }
}

void StorageManager::reportArchive(std::ofstream& ofs, const ChessClub& club) {
    bool anyArchived = false;
    for (const auto& member : club.getPlayers()) {
        if (member->isArchived()) { anyArchived = true; break; }
    }
    if (!anyArchived) {
        for (const auto& ev : club.getEvents()) {
            if (ev->isArchived()) { anyArchived = true; break; }
        }
    }
    if (!anyArchived) {
        for (const auto& m : club.getMatches()) {
            if (m->isArchived()) { anyArchived = true; break; }
        }
    }
    if (!anyArchived) {
        return;
    }

    ofs << "АРХИВ:\n";
    for (const auto& member : club.getPlayers()) {
        if (member->isArchived()) {
            ofs << "  - [" << member->getRole() << "] " << member->getFullName()
                << " | ID: " << member->getId()
                << " | " << member->getRatings() << "\n";
        }
    }
    for (const auto& ev : club.getEvents()) {
        if (ev->isArchived()) {
            ofs << "  - [" << ev->getType() << "] " << ev->getTitle()
                << " | ID: " << ev->getId() << "\n";
        }
    }
    for (const auto& m : club.getMatches()) {
        if (m->isArchived()) {
            ofs << "  - [Партия] " << m->getWhitePlayer()->getFullName()
                << " vs " << m->getBlackPlayer()->getFullName()
                << " | ID: " << m->getId() << "\n";
        }
    }
    ofs << "\n";
}

void StorageManager::logAction(const std::string& logFilename, const std::string& action) {
    std::ofstream ofs(logFilename, std::ios::app);
    if (!ofs.is_open()) throw InvalidOperationException("не удалось открыть лог-файл");

    const auto now = std::chrono::system_clock::now();
    const auto localNow = std::chrono::floor<std::chrono::seconds>(
        std::chrono::current_zone()->to_local(now));
    const std::string timestamp = std::format("{:%F %T}", localNow);

    ofs << "[" << timestamp << "] " << action << "\n";
}