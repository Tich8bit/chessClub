#pragma once

#include <memory>
#include <string>
#include <vector>

class ChessGame {
public:
    enum class Status { InProgress, Checkmate, Stalemate, Draw, Resigned };
    enum class EndReason {
        None,
        Checkmate,
        Stalemate,
        InsufficientMaterial,
        FiftyMoves,
        Repetition,
        Resignation,
        Agreement
    };

    ChessGame();
    ~ChessGame();

    ChessGame(const ChessGame&) = delete;
    ChessGame& operator=(const ChessGame&) = delete;

    bool makeMove(const std::string& uci);
    bool undoMove();
    void reset();

    void resign(bool whiteSide);
    void agreeDraw();

    bool isOver() const;
    Status status() const;
    EndReason endReason() const;
    bool whiteWon() const;
    bool blackWon() const;

    bool inCheck() const;
    bool whiteToMove() const;
    std::string fen() const;

    std::vector<std::string> legalMoves() const;
    const std::vector<std::string>& history() const;

    char pieceAt(int square) const;
    int kingSquare(bool white) const;

    bool replay(const std::vector<std::string>& moves);

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};