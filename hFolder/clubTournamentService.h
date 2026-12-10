#pragma once

class chessClub;

class clubTournamentService {
public:
    explicit clubTournamentService(chessClub& club);

    bool enrollPlayer(int tournamentId, int playerId) const;
    bool withdrawPlayer(int tournamentId, int playerId) const;

private:
    chessClub& _club;
};