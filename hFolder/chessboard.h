#pragma once

#include <array>
#include <iosfwd>
#include <string>
#include <vector>

#include "chessmove.h"
#include "chesspiece.h"

class ChessBoard {
public:
    enum class PositionState {
        Normal,
        Checkmate,
        Stalemate,
        InsufficientMaterial
    };

    struct MinorPieceCounts {
        int wKnights = 0;
        int bKnights = 0;
        int wLightBishops = 0;
        int wDarkBishops = 0;
        int bLightBishops = 0;
        int bDarkBishops = 0;
    };

    ChessBoard();

    void reset();
    ChessPiece pieceAt(int square) const;
    bool whiteToMove() const;
    int kingSquare(bool white) const;
    bool isSquareAttacked(int square, PieceColor byColor) const;
    bool inCheck(bool white) const;

    std::vector<ChessMove> pseudoLegalMoves() const;
    std::vector<ChessMove> legalMoves() const;

    bool makeMove(const ChessMove& move);
    bool undoMove();

    PositionState evaluateState() const;
    std::string toFen() const;

private:
    struct UndoRecord {
        ChessMove move;
        ChessPiece movedPiece;
        bool prevWhiteTurn;
        bool wCastleK;
        bool wCastleQ;
        bool bCastleK;
        bool bCastleQ;
        int prevEnPassant;
    };

    std::array<ChessPiece, 64> _squares{};
    bool _whiteTurn = true;
    bool _wCastleK = true;
    bool _wCastleQ = true;
    bool _bCastleK = true;
    bool _bCastleQ = true;
    int _enPassantSquare = -1;
    std::vector<UndoRecord> _history;

    bool isAttackedByPawn(int file, int rank, PieceColor byColor) const;
    template <std::size_t N>
    bool isAttackedByOffsets(int file,
                             int rank,
                             PieceColor byColor,
                             PieceType pieceType,
                             const std::array<int, N>& dFile,
                             const std::array<int, N>& dRank) const;
    bool checkRaySquare(int toSq, PieceColor byColor, PieceType firstType, PieceType secondType, bool& hitPiece) const;
    template <std::size_t N>
    bool isAttackedBySliding(int file,
                             int rank,
                             PieceColor byColor,
                             PieceType firstType,
                             PieceType secondType,
                             const std::array<int, N>& dFile,
                             const std::array<int, N>& dRank) const;

    void generatePawnForwardMoves(int sq, int f, int r, int dir, int startRank, int promoRank, std::vector<ChessMove>& out) const;
    void generatePawnCaptureMoves(int sq, int f, int r, int oneRank, PieceColor enemy, int promoRank, std::vector<ChessMove>& out) const;
    void generatePawnMoves(int sq, std::vector<ChessMove>& out) const;
    void generateKnightMoves(int sq, std::vector<ChessMove>& out) const;
    static void stepSlidingRay(int sq, const ChessPiece& piece, int toSq, const ChessPiece& target, std::vector<ChessMove>& out, bool& stop);
    template <std::size_t N>
    void generateSlidingMoves(int sq,
                              const std::array<int, N>& dFile,
                              const std::array<int, N>& dRank,
                              std::vector<ChessMove>& out) const;
    bool canCastleSide(int homeRank, int rookFile, int passFile1, int passFile2, PieceColor color, PieceColor enemy) const;
    void addCastlingMoves(int sq, PieceColor color, PieceColor enemy, std::vector<ChessMove>& out) const;
    void generateKingMoves(int sq, std::vector<ChessMove>& out) const;
    void applyCastlingOnBoard(const ChessMove& move);
    void updateCastlingRights(const ChessPiece& piece, const ChessMove& move);
    void applyMoveRaw(const ChessMove& move);
    void undoCastlingOnBoard(const ChessPiece& movedPiece, const ChessMove& move);
    static void countMinorPiece(int sq, const ChessPiece& p, MinorPieceCounts& counts);
    void appendFenRank(std::ostringstream& out, int rank) const;
};