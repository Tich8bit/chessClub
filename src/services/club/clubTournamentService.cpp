#include "clubTournamentService.h"

#include <vector>

#include "chessClub.h"
#include "exceptions/exception.h"
#include "match.h"
#include "player.h"
#include "tournament.h"

clubTournamentService::clubTournamentService(chessClub& club)
    : _club(club)
{
}

bool clubTournamentService::enrollPlayer(int tournamentId, int playerId) const
{
    auto tournament = _club.findEventById(tournamentId);
    if (!tournament || tournament->isArchived()) {
        return false;
    }

    auto player = _club.findPlayerById(playerId);
    if (!player || player->isArchived()) {
        return false;
    }

    if (tournament->hasParticipant(playerId)) {
        return false;
    }

    try {
        *tournament += player;
    } catch (const ChessException&) {
        return false;
    }

    return true;
}

bool clubTournamentService::withdrawPlayer(int tournamentId, int playerId) const
{
    auto tournament = _club.findEventById(tournamentId);
    if (!tournament) {
        return false;
    }

    std::vector<int> matchIdsToRemove;
    for (const auto& match : tournament->getMatches()) {
        if (!match) {
            continue;
        }
        const bool wMatch = match->getWhitePlayer() && match->getWhitePlayer()->getId() == playerId;
        if (const bool bMatch = match->getBlackPlayer() && match->getBlackPlayer()->getId() == playerId;
            !wMatch && !bMatch) {
            continue;
        }

        if (!match->getResult().isPlayed()) {
            matchIdsToRemove.push_back(match->getId());
        } else {
            match->setTournamentId(0);
            match->setArchived(true);
        }
    }

    for (const int matchId : matchIdsToRemove) {
        _club.removeMatch(matchId);
    }

    return tournament->removeParticipant(playerId);
}