#include "chessboard.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace {

constexpr std::array<int, 8> KNIGHT_DF{-2, -2, -1, -1, 1, 1, 2, 2};
constexpr std::array<int, 8> KNIGHT_DR{-1, 1, -2, 2, -2, 2, -1, 1};

constexpr std::array<int, 4> BISHOP_DF{-1, -1, 1, 1};
constexpr std::array<int, 4> BISHOP_DR{-1, 1, -1, 1};

constexpr std::array<int, 4> ROOK_DF{-1, 1, 0, 0};
constexpr std::array<int, 4> ROOK_DR{0, 0, -1, 1};

constexpr std::array<int, 8> QUEEN_DF{-1, -1, 1, 1, -1, 1, 0, 0};
constexpr std::array<int, 8> QUEEN_DR{-1, 1, -1, 1, 0, 0, -1, 1};

constexpr std::array<int, 8> KING_DF{-1, -1, 1, 1, -1, 1, 0, 0};
constexpr std::array<int, 8> KING_DR{-1, 1, -1, 1, 0, 0, -1, 1};

inline int makeSq(int file, int rank)
{
    return rank * 8 + file;
}

inline int fileOf(int sq)
{
    return sq % 8;
}

inline int rankOf(int sq)
{
    return sq / 8;
}

inline bool onBoard(int file, int rank)
{
    return file >= 0 && file < 8 && rank >= 0 && rank < 8;
}

inline PieceColor oppositeColor(PieceColor c)
{
    if (c == PieceColor::White) return PieceColor::Black;
    if (c == PieceColor::Black) return PieceColor::White;
    return PieceColor::None;
}

inline bool isKingCastleStep(const ChessPiece& movedPiece, int fromSq, int toSq)
{
    return movedPiece.type == PieceType::King
        && rankOf(fromSq) == rankOf(toSq)
        && std::abs(fileOf(toSq) - fileOf(fromSq)) == 2;
}

} // namespace

ChessBoard::ChessBoard()
{
    reset();
}

void ChessBoard::reset()
{
    _squares.fill(ChessPiece{});
    _history.clear();
    _whiteTurn = true;
    _wCastleK = true;
    _wCastleQ = true;
    _bCastleK = true;
    _bCastleQ = true;
    _enPassantSquare = -1;

    const std::string backRank = "RNBQKBNR";
    for (int f = 0; f < 8; ++f) {
        _squares[makeSq(f, 0)] = ChessPiece::fromChar(backRank[f]);
        _squares[makeSq(f, 1)] = ChessPiece{PieceColor::White, PieceType::Pawn};
        _squares[makeSq(f, 6)] = ChessPiece{PieceColor::Black, PieceType::Pawn};
        _squares[makeSq(f, 7)] = ChessPiece::fromChar(
            static_cast<char>(std::tolower(static_cast<unsigned char>(backRank[f]))));
    }
}

ChessPiece ChessBoard::pieceAt(int square) const
{
    if (square < 0 || square >= 64) {
        return ChessPiece{};
    }
    return _squares[static_cast<size_t>(square)];
}

bool ChessBoard::whiteToMove() const
{
    return _whiteTurn;
}

int ChessBoard::kingSquare(bool white) const
{
    const PieceColor targetColor = white ? PieceColor::White : PieceColor::Black;
    for (int sq = 0; sq < 64; ++sq) {
        const auto& p = _squares[static_cast<size_t>(sq)];
        if (p.color == targetColor && p.type == PieceType::King) {
            return sq;
        }
    }
    return -1;
}

bool ChessBoard::isSquareAttacked(int square, PieceColor byColor) const
{
    if (square < 0 || square >= 64 || byColor == PieceColor::None) {
        return false;
    }

    const int tf = fileOf(square);
    const int tr = rankOf(square);

    const int pawnDir = (byColor == PieceColor::White) ? -1 : 1;
    const int pawnRank = tr + pawnDir;
    if (onBoard(tf - 1, pawnRank)) {
        const auto p = pieceAt(makeSq(tf - 1, pawnRank));
        if (p.color == byColor && p.type == PieceType::Pawn) {
            return true;
        }
    }
    if (onBoard(tf + 1, pawnRank)) {
        const auto p = pieceAt(makeSq(tf + 1, pawnRank));
        if (p.color == byColor && p.type == PieceType::Pawn) {
            return true;
        }
    }

    for (std::size_t i = 0; i < 8; ++i) {
        const int nf = tf + KNIGHT_DF[i];
        const int nr = tr + KNIGHT_DR[i];
        if (!onBoard(nf, nr)) {
            continue;
        }
        const auto p = pieceAt(makeSq(nf, nr));
        if (p.color == byColor && p.type == PieceType::Knight) {
            return true;
        }
    }

    for (std::size_t d = 0; d < 4; ++d) {
        int nf = tf + BISHOP_DF[d];
        int nr = tr + BISHOP_DR[d];
        while (onBoard(nf, nr)) {
            const auto p = pieceAt(makeSq(nf, nr));
            if (p.color != PieceColor::None) {
                if (p.color == byColor && (p.type == PieceType::Bishop || p.type == PieceType::Queen)) {
                    return true;
                }
                break;
            }
            nf += BISHOP_DF[d];
            nr += BISHOP_DR[d];
        }
    }

    for (std::size_t d = 0; d < 4; ++d) {
        int nf = tf + ROOK_DF[d];
        int nr = tr + ROOK_DR[d];
        while (onBoard(nf, nr)) {
            const auto p = pieceAt(makeSq(nf, nr));
            if (p.color != PieceColor::None) {
                if (p.color == byColor && (p.type == PieceType::Rook || p.type == PieceType::Queen)) {
                    return true;
                }
                break;
            }
            nf += ROOK_DF[d];
            nr += ROOK_DR[d];
        }
    }

    for (std::size_t i = 0; i < 8; ++i) {
        const int nf = tf + KING_DF[i];
        const int nr = tr + KING_DR[i];
        if (!onBoard(nf, nr)) {
            continue;
        }
        const auto p = pieceAt(makeSq(nf, nr));
        if (p.color == byColor && p.type == PieceType::King) {
            return true;
        }
    }

    return false;
}

bool ChessBoard::inCheck(bool white) const
{
    const int kSq = kingSquare(white);
    if (kSq < 0) {
        return false;
    }
    return isSquareAttacked(kSq, white ? PieceColor::Black : PieceColor::White);
}

void ChessBoard::generatePawnMoves(int sq, std::vector<ChessMove>& out) const
{
    const ChessPiece pawn = pieceAt(sq);
    if (pawn.type != PieceType::Pawn || pawn.color == PieceColor::None) {
        return;
    }

    const bool isWhite = (pawn.color == PieceColor::White);
    const PieceColor enemy = oppositeColor(pawn.color);
    const int f = fileOf(sq);
    const int r = rankOf(sq);
    const int dir = isWhite ? 1 : -1;
    const int startRank = isWhite ? 1 : 6;
    const int promoRank = isWhite ? 7 : 0;

    auto pushPawnMove = [&](int toSq, ChessPiece captured, bool ep) {
        if (captured.type == PieceType::King) {
            return;
        }
        const int toRank = rankOf(toSq);
        if (toRank == promoRank) {
            static constexpr PieceType promos[4] = {
                PieceType::Queen, PieceType::Rook, PieceType::Bishop, PieceType::Knight
            };
            for (PieceType pt : promos) {
                ChessMove m;
                m.from = sq;
                m.to = toSq;
                m.promotion = pt;
                m.captured = captured;
                m.isEnPassant = ep;
                out.push_back(m);
            }
        } else {
            ChessMove m;
            m.from = sq;
            m.to = toSq;
            m.captured = captured;
            m.isEnPassant = ep;
            out.push_back(m);
        }
    };

    const int oneRank = r + dir;
    if (onBoard(f, oneRank)) {
        const int to1 = makeSq(f, oneRank);
        if (pieceAt(to1).color == PieceColor::None) {
            pushPawnMove(to1, ChessPiece{}, false);

            const int twoRank = r + 2 * dir;
            if (r == startRank && onBoard(f, twoRank)) {
                const int to2 = makeSq(f, twoRank);
                if (pieceAt(to2).color == PieceColor::None) {
                    ChessMove m;
                    m.from = sq;
                    m.to = to2;
                    out.push_back(m);
                }
            }
        }
    }

    for (int df : {-1, 1}) {
        const int nf = f + df;
        if (!onBoard(nf, oneRank)) {
            continue;
        }
        const int toSq = makeSq(nf, oneRank);
        const ChessPiece target = pieceAt(toSq);
        if (target.color == enemy && target.type != PieceType::King) {
            pushPawnMove(toSq, target, false);
        } else if (toSq == _enPassantSquare) {
            const int capSq = makeSq(nf, r);
            const ChessPiece capPawn = pieceAt(capSq);
            if (capPawn.color == enemy && capPawn.type == PieceType::Pawn) {
                pushPawnMove(toSq, capPawn, true);
            }
        }
    }
}

void ChessBoard::generateKnightMoves(int sq, std::vector<ChessMove>& out) const
{
    const ChessPiece piece = pieceAt(sq);
    if (piece.type != PieceType::Knight || piece.color == PieceColor::None) {
        return;
    }

    const int f = fileOf(sq);
    const int r = rankOf(sq);
    for (std::size_t i = 0; i < 8; ++i) {
        const int nf = f + KNIGHT_DF[i];
        const int nr = r + KNIGHT_DR[i];
        if (!onBoard(nf, nr)) {
            continue;
        }
        const int toSq = makeSq(nf, nr);
        const ChessPiece target = pieceAt(toSq);
        if (target.color == piece.color || target.type == PieceType::King) {
            continue;
        }
        ChessMove m;
        m.from = sq;
        m.to = toSq;
        m.captured = target;
        out.push_back(m);
    }
}

template <std::size_t N>
void ChessBoard::generateSlidingMoves(int sq,
                                      const std::array<int, N>& dFile,
                                      const std::array<int, N>& dRank,
                                      std::vector<ChessMove>& out) const
{
    const ChessPiece piece = pieceAt(sq);
    if (piece.color == PieceColor::None) {
        return;
    }

    const int f = fileOf(sq);
    const int r = rankOf(sq);
    for (std::size_t d = 0; d < N; ++d) {
        int nf = f + dFile[d];
        int nr = r + dRank[d];
        while (onBoard(nf, nr)) {
            const int toSq = makeSq(nf, nr);
            const ChessPiece target = pieceAt(toSq);
            if (target.color == PieceColor::None) {
                ChessMove m;
                m.from = sq;
                m.to = toSq;
                out.push_back(m);
            } else {
                if (target.color != piece.color && target.type != PieceType::King) {
                    ChessMove m;
                    m.from = sq;
                    m.to = toSq;
                    m.captured = target;
                    out.push_back(m);
                }
                break;
            }
            nf += dFile[d];
            nr += dRank[d];
        }
    }
}

void ChessBoard::generateKingMoves(int sq, std::vector<ChessMove>& out) const
{
    const ChessPiece king = pieceAt(sq);
    if (king.type != PieceType::King || king.color == PieceColor::None) {
        return;
    }

    const bool isWhite = (king.color == PieceColor::White);
    const PieceColor enemy = oppositeColor(king.color);
    const int f = fileOf(sq);
    const int r = rankOf(sq);

    for (std::size_t i = 0; i < 8; ++i) {
        const int nf = f + KING_DF[i];
        const int nr = r + KING_DR[i];
        if (!onBoard(nf, nr)) {
            continue;
        }
        const int toSq = makeSq(nf, nr);
        const ChessPiece target = pieceAt(toSq);
        if (target.color == king.color || target.type == PieceType::King) {
            continue;
        }
        ChessMove m;
        m.from = sq;
        m.to = toSq;
        m.captured = target;
        out.push_back(m);
    }

    const int homeRank = isWhite ? 0 : 7;
    if (r == homeRank && f == 4 && !isSquareAttacked(sq, enemy)) {
        const bool canK = isWhite ? _wCastleK : _bCastleK;
        if (canK) {
            const int f1 = makeSq(5, homeRank);
            const int g1 = makeSq(6, homeRank);
            const int h1 = makeSq(7, homeRank);
            const auto rook = pieceAt(h1);
            if (pieceAt(f1).color == PieceColor::None
                && pieceAt(g1).color == PieceColor::None
                && rook.color == king.color && rook.type == PieceType::Rook
                && !isSquareAttacked(f1, enemy)
                && !isSquareAttacked(g1, enemy)) {
                ChessMove m;
                m.from = sq;
                m.to = g1;
                m.isCastling = true;
                out.push_back(m);
            }
        }

        const bool canQ = isWhite ? _wCastleQ : _bCastleQ;
        if (canQ) {
            const int d1 = makeSq(3, homeRank);
            const int c1 = makeSq(2, homeRank);
            const int b1 = makeSq(1, homeRank);
            const int a1 = makeSq(0, homeRank);
            const auto rook = pieceAt(a1);
            if (pieceAt(d1).color == PieceColor::None
                && pieceAt(c1).color == PieceColor::None
                && pieceAt(b1).color == PieceColor::None
                && rook.color == king.color && rook.type == PieceType::Rook
                && !isSquareAttacked(d1, enemy)
                && !isSquareAttacked(c1, enemy)) {
                ChessMove m;
                m.from = sq;
                m.to = c1;
                m.isCastling = true;
                out.push_back(m);
            }
        }
    }
}

std::vector<ChessMove> ChessBoard::pseudoLegalMoves() const
{
    std::vector<ChessMove> moves;
    moves.reserve(64);

    const PieceColor side = _whiteTurn ? PieceColor::White : PieceColor::Black;
    for (int sq = 0; sq < 64; ++sq) {
        const ChessPiece p = pieceAt(sq);
        if (p.color != side) {
            continue;
        }
        switch (p.type) {
        case PieceType::Pawn:
            generatePawnMoves(sq, moves);
            break;
        case PieceType::Knight:
            generateKnightMoves(sq, moves);
            break;
        case PieceType::Bishop:
            generateSlidingMoves(sq, BISHOP_DF, BISHOP_DR, moves);
            break;
        case PieceType::Rook:
            generateSlidingMoves(sq, ROOK_DF, ROOK_DR, moves);
            break;
        case PieceType::Queen:
            generateSlidingMoves(sq, QUEEN_DF, QUEEN_DR, moves);
            break;
        case PieceType::King:
            generateKingMoves(sq, moves);
            break;
        case PieceType::None:
            break;
        }
    }

    return moves;
}

std::vector<ChessMove> ChessBoard::legalMoves() const
{
    std::vector<ChessMove> pseudo = pseudoLegalMoves();
    std::vector<ChessMove> legal;
    legal.reserve(pseudo.size());

    ChessBoard scratch(*this);
    const bool moverIsWhite = _whiteTurn;

    for (const auto& m : pseudo) {
        scratch.applyMoveRaw(m);
        if (!scratch.inCheck(moverIsWhite)) {
            legal.push_back(m);
        }
        scratch = *this;
    }

    return legal;
}

void ChessBoard::applyMoveRaw(const ChessMove& move)
{
    UndoRecord rec;
    rec.move = move;
    rec.movedPiece = pieceAt(move.from);
    rec.prevWhiteTurn = _whiteTurn;
    rec.wCastleK = _wCastleK;
    rec.wCastleQ = _wCastleQ;
    rec.bCastleK = _bCastleK;
    rec.bCastleQ = _bCastleQ;
    rec.prevEnPassant = _enPassantSquare;
    _history.push_back(rec);

    const ChessPiece piece = pieceAt(move.from);
    _squares[static_cast<size_t>(move.from)] = ChessPiece{};
    _enPassantSquare = -1;

    if (move.isEnPassant) {
        const int capSq = makeSq(fileOf(move.to), rankOf(move.from));
        _squares[static_cast<size_t>(capSq)] = ChessPiece{};
    }

    ChessPiece placed = piece;
    if (piece.type == PieceType::Pawn && move.promotion != PieceType::None) {
        placed.type = move.promotion;
    }
    _squares[static_cast<size_t>(move.to)] = placed;

    if (move.isCastling || isKingCastleStep(piece, move.from, move.to)) {
        const int rRank = rankOf(move.to);
        if (fileOf(move.to) == 6) {
            _squares[static_cast<size_t>(makeSq(5, rRank))] = pieceAt(makeSq(7, rRank));
            _squares[static_cast<size_t>(makeSq(7, rRank))] = ChessPiece{};
        } else if (fileOf(move.to) == 2) {
            _squares[static_cast<size_t>(makeSq(3, rRank))] = pieceAt(makeSq(0, rRank));
            _squares[static_cast<size_t>(makeSq(0, rRank))] = ChessPiece{};
        }
    }

    if (piece.type == PieceType::Pawn && std::abs(rankOf(move.to) - rankOf(move.from)) == 2) {
        const int midRank = (rankOf(move.from) + rankOf(move.to)) / 2;
        _enPassantSquare = makeSq(fileOf(move.from), midRank);
    }

    if (piece.type == PieceType::King) {
        if (piece.color == PieceColor::White) {
            _wCastleK = false;
            _wCastleQ = false;
        } else if (piece.color == PieceColor::Black) {
            _bCastleK = false;
            _bCastleQ = false;
        }
    }

    if (move.from == makeSq(0, 0) || move.to == makeSq(0, 0)) _wCastleQ = false;
    if (move.from == makeSq(7, 0) || move.to == makeSq(7, 0)) _wCastleK = false;
    if (move.from == makeSq(0, 7) || move.to == makeSq(0, 7)) _bCastleQ = false;
    if (move.from == makeSq(7, 7) || move.to == makeSq(7, 7)) _bCastleK = false;

    _whiteTurn = !_whiteTurn;
}

bool ChessBoard::makeMove(const ChessMove& move)
{
    if (move.from < 0 || move.from >= 64 || move.to < 0 || move.to >= 64) {
        return false;
    }

    const ChessPiece destPiece = pieceAt(move.to);
    if (destPiece.type == PieceType::King) {
        return false;
    }

    const auto legal = legalMoves();
    const bool matchesLegal = std::any_of(legal.begin(), legal.end(), [&move](const ChessMove& cand) {
        if (cand.from != move.from || cand.to != move.to) {
            return false;
        }
        if (move.promotion != PieceType::None) {
            return cand.promotion == move.promotion;
        }
        return cand.promotion == PieceType::None || cand.promotion == PieceType::Queen;
    });

    if (!matchesLegal) {
        return false;
    }

    ChessMove chosen = move;
    if (pieceAt(move.from).type == PieceType::Pawn
        && (rankOf(move.to) == 7 || rankOf(move.to) == 0)
        && chosen.promotion == PieceType::None) {
        chosen.promotion = PieceType::Queen;
    }

    applyMoveRaw(chosen);
    return true;
}

bool ChessBoard::undoMove()
{
    if (_history.empty()) {
        return false;
    }

    const UndoRecord rec = _history.back();
    _history.pop_back();

    const ChessMove& move = rec.move;
    _whiteTurn = rec.prevWhiteTurn;
    _wCastleK = rec.wCastleK;
    _wCastleQ = rec.wCastleQ;
    _bCastleK = rec.bCastleK;
    _bCastleQ = rec.bCastleQ;
    _enPassantSquare = rec.prevEnPassant;

    _squares[static_cast<size_t>(move.from)] = rec.movedPiece;
    _squares[static_cast<size_t>(move.to)] = move.captured;

    if (move.isEnPassant) {
        _squares[static_cast<size_t>(move.to)] = ChessPiece{};
        const int capSq = makeSq(fileOf(move.to), rankOf(move.from));
        _squares[static_cast<size_t>(capSq)] = move.captured;
    }

    if (move.isCastling || isKingCastleStep(rec.movedPiece, move.from, move.to)) {
        const int rRank = rankOf(move.to);
        if (fileOf(move.to) == 6) {
            _squares[static_cast<size_t>(makeSq(7, rRank))] = pieceAt(makeSq(5, rRank));
            _squares[static_cast<size_t>(makeSq(5, rRank))] = ChessPiece{};
        } else if (fileOf(move.to) == 2) {
            _squares[static_cast<size_t>(makeSq(0, rRank))] = pieceAt(makeSq(3, rRank));
            _squares[static_cast<size_t>(makeSq(3, rRank))] = ChessPiece{};
        }
    }

    return true;
}

ChessBoard::PositionState ChessBoard::evaluateState() const
{
    if (legalMoves().empty()) {
        if (inCheck(_whiteTurn)) {
            return PositionState::Checkmate;
        }
        return PositionState::Stalemate;
    }

    int wKnights = 0, bKnights = 0;
    int wLightBishops = 0, wDarkBishops = 0;
    int bLightBishops = 0, bDarkBishops = 0;

    for (int sq = 0; sq < 64; ++sq) {
        const ChessPiece p = pieceAt(sq);
        if (p.color == PieceColor::None || p.type == PieceType::King) {
            continue;
        }
        if (p.type == PieceType::Pawn || p.type == PieceType::Rook || p.type == PieceType::Queen) {
            return PositionState::Normal;
        }
        const bool lightSq = ((fileOf(sq) + rankOf(sq)) % 2) == 1;
        if (p.color == PieceColor::White) {
            if (p.type == PieceType::Knight) ++wKnights;
            else if (p.type == PieceType::Bishop) {
                if (lightSq) ++wLightBishops;
                else ++wDarkBishops;
            }
        } else {
            if (p.type == PieceType::Knight) ++bKnights;
            else if (p.type == PieceType::Bishop) {
                if (lightSq) ++bLightBishops;
                else ++bDarkBishops;
            }
        }
    }

    const int wBishops = wLightBishops + wDarkBishops;
    const int bBishops = bLightBishops + bDarkBishops;
    const int wMinor = wKnights + wBishops;
    const int bMinor = bKnights + bBishops;

    if (wMinor == 0 && bMinor == 0) {
        return PositionState::InsufficientMaterial;
    }
    if ((wMinor == 1 && bMinor == 0) || (bMinor == 1 && wMinor == 0)) {
        return PositionState::InsufficientMaterial;
    }
    if (wBishops == 1 && bBishops == 1 && wKnights == 0 && bKnights == 0) {
        const bool wLight = (wLightBishops > 0);
        const bool bLight = (bLightBishops > 0);
        if (wLight == bLight) {
            return PositionState::InsufficientMaterial;
        }
    }

    return PositionState::Normal;
}

std::string ChessBoard::toFen() const
{
    std::ostringstream out;
    for (int r = 7; r >= 0; --r) {
        int empty = 0;
        for (int f = 0; f < 8; ++f) {
            const ChessPiece p = pieceAt(makeSq(f, r));
            if (p.isEmpty()) {
                ++empty;
            } else {
                if (empty > 0) {
                    out << empty;
                    empty = 0;
                }
                out << p.toChar();
            }
        }
        if (empty > 0) {
            out << empty;
        }
        if (r > 0) {
            out << '/';
        }
    }

    out << ' ' << (_whiteTurn ? 'w' : 'b') << ' ';

    std::string castling;
    if (_wCastleK) castling += 'K';
    if (_wCastleQ) castling += 'Q';
    if (_bCastleK) castling += 'k';
    if (_bCastleQ) castling += 'q';
    out << (castling.empty() ? "-" : castling) << ' ';

    if (_enPassantSquare >= 0 && _enPassantSquare < 64) {
        const char epFile = static_cast<char>('a' + fileOf(_enPassantSquare));
        const char epRank = static_cast<char>('1' + rankOf(_enPassantSquare));
        out << epFile << epRank;
    } else {
        out << '-';
    }

    out << " 0 1";
    return out.str();
}

template void ChessBoard::generateSlidingMoves<4>(
    int, const std::array<int, 4>&, const std::array<int, 4>&, std::vector<ChessMove>&) const;
template void ChessBoard::generateSlidingMoves<8>(
    int, const std::array<int, 8>&, const std::array<int, 8>&, std::vector<ChessMove>&) const;