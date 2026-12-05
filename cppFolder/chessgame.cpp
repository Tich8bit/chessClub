#include "chessgame.h"

#include <cctype>
#include <cstdlib>
#include <utility>

#include "chessboard.h"
#include "chessmove.h"
#include "chesspiece.h"

namespace {

int parseSquare(const std::string& s, size_t offset)
{
    if (offset + 1 >= s.size()) {
        return -1;
    }
    const char fc = static_cast<char>(std::tolower(static_cast<unsigned char>(s[offset])));
    const char rc = s[offset + 1];
    if (fc < 'a' || fc > 'h' || rc < '1' || rc > '8') {
        return -1;
    }
    return (rc - '1') * 8 + (fc - 'a');
}

PieceType parsePromotion(const std::string& uci)
{
    if (uci.size() < 5) {
        return PieceType::None;
    }
    switch (std::tolower(static_cast<unsigned char>(uci[4]))) {
    case 'q': return PieceType::Queen;
    case 'r': return PieceType::Rook;
    case 'b': return PieceType::Bishop;
    case 'n': return PieceType::Knight;
    default:  return PieceType::None;
    }
}

std::string formatUci(const ChessMove& m)
{
    if (m.from < 0 || m.from >= 64 || m.to < 0 || m.to >= 64) {
        return {};
    }
    std::string out;
    out.push_back(static_cast<char>('a' + (m.from % 8)));
    out.push_back(static_cast<char>('1' + (m.from / 8)));
    out.push_back(static_cast<char>('a' + (m.to % 8)));
    out.push_back(static_cast<char>('1' + (m.to / 8)));

    if (m.promotion != PieceType::None) {
        char pc = 'q';
        switch (m.promotion) {
        case PieceType::Queen:  pc = 'q'; break;
        case PieceType::Rook:   pc = 'r'; break;
        case PieceType::Bishop: pc = 'b'; break;
        case PieceType::Knight: pc = 'n'; break;
        default:                pc = 'q'; break;
        }
        out.push_back(pc);
    }
    return out;
}

} // namespace

struct ChessGame::Impl {
    ChessBoard board;
    std::vector<std::string> moves;
    Status status = Status::InProgress;
    EndReason endReason = EndReason::None;
    bool whiteWon = false;
    bool blackWon = false;

    void refreshState()
    {
        if (status == Status::Resigned || status == Status::Draw) {
            return;
        }

        const auto pos = board.evaluateState();
        if (pos == ChessBoard::PositionState::Checkmate) {
            status = Status::Checkmate;
            endReason = EndReason::Checkmate;
            const bool whiteMated = board.whiteToMove();
            whiteWon = !whiteMated;
            blackWon = whiteMated;
            return;
        }

        if (pos == ChessBoard::PositionState::Stalemate) {
            status = Status::Stalemate;
            endReason = EndReason::Stalemate;
            whiteWon = false;
            blackWon = false;
            return;
        }

        if (pos == ChessBoard::PositionState::InsufficientMaterial) {
            status = Status::Draw;
            endReason = EndReason::InsufficientMaterial;
            whiteWon = false;
            blackWon = false;
            return;
        }

        status = Status::InProgress;
        endReason = EndReason::None;
        whiteWon = false;
        blackWon = false;
    }
};

ChessGame::ChessGame()
    : _impl(std::make_unique<Impl>())
{
    _impl->refreshState();
}

ChessGame::~ChessGame() = default;

bool ChessGame::makeMove(const std::string& uci)
{
    if (!_impl || isOver()) {
        return false;
    }

    const int fromSq = parseSquare(uci, 0);
    const int toSq = parseSquare(uci, 2);
    if (fromSq < 0 || toSq < 0) {
        return false;
    }

    ChessMove move;
    move.from = fromSq;
    move.to = toSq;
    move.promotion = parsePromotion(uci);

    const ChessPiece movingPiece = _impl->board.pieceAt(fromSq);
    if (movingPiece.type == PieceType::Pawn
        && (toSq / 8 == 7 || toSq / 8 == 0)
        && move.promotion == PieceType::None) {
        move.promotion = PieceType::Queen;
    }

    if (!_impl->board.makeMove(move)) {
        return false;
    }

    std::string recorded = uci;
    if (move.promotion != PieceType::None && recorded.size() < 5) {
        recorded = formatUci(move);
    }
    _impl->moves.push_back(std::move(recorded));
    _impl->refreshState();
    return true;
}

bool ChessGame::undoMove()
{
    if (!_impl || _impl->moves.empty()) {
        return false;
    }

    if (!_impl->board.undoMove()) {
        return false;
    }

    _impl->moves.pop_back();
    _impl->status = Status::InProgress;
    _impl->endReason = EndReason::None;
    _impl->whiteWon = false;
    _impl->blackWon = false;
    _impl->refreshState();
    return true;
}

void ChessGame::resign(bool whiteSide)
{
    if (!_impl) {
        return;
    }
    _impl->status = Status::Resigned;
    _impl->endReason = EndReason::Resignation;
    _impl->whiteWon = !whiteSide;
    _impl->blackWon = whiteSide;
}

void ChessGame::agreeDraw()
{
    if (!_impl) {
        return;
    }
    _impl->status = Status::Draw;
    _impl->endReason = EndReason::Agreement;
    _impl->whiteWon = false;
    _impl->blackWon = false;
}

bool ChessGame::isOver() const
{
    return _impl && _impl->status != Status::InProgress;
}

ChessGame::Status ChessGame::status() const
{
    return _impl ? _impl->status : Status::InProgress;
}

ChessGame::EndReason ChessGame::endReason() const
{
    return _impl ? _impl->endReason : EndReason::None;
}

bool ChessGame::whiteWon() const
{
    return _impl && _impl->whiteWon;
}

bool ChessGame::blackWon() const
{
    return _impl && _impl->blackWon;
}

bool ChessGame::inCheck() const
{
    return _impl && _impl->board.inCheck(_impl->board.whiteToMove());
}

bool ChessGame::whiteToMove() const
{
    return _impl && _impl->board.whiteToMove();
}

std::string ChessGame::fen() const
{
    return _impl ? _impl->board.toFen() : std::string();
}

std::vector<std::string> ChessGame::legalMoves() const
{
    std::vector<std::string> out;
    if (!_impl || isOver()) {
        return out;
    }

    const auto list = _impl->board.legalMoves();
    out.reserve(list.size());
    for (const auto& m : list) {
        out.push_back(formatUci(m));
    }
    return out;
}

const std::vector<std::string>& ChessGame::history() const
{
    static const std::vector<std::string> empty;
    return _impl ? _impl->moves : empty;
}

char ChessGame::pieceAt(int square) const
{
    if (!_impl) {
        return '.';
    }
    const ChessPiece p = _impl->board.pieceAt(square);
    return p.isEmpty() ? '.' : p.toChar();
}

int ChessGame::kingSquare(bool white) const
{
    return _impl ? _impl->board.kingSquare(white) : -1;
}

bool ChessGame::replay(const std::vector<std::string>& moves)
{
    if (!_impl) {
        return false;
    }

    _impl->board.reset();
    _impl->moves.clear();
    _impl->status = Status::InProgress;
    _impl->endReason = EndReason::None;
    _impl->whiteWon = false;
    _impl->blackWon = false;

    for (const auto& m : moves) {
        if (!makeMove(m)) {
            _impl->board.reset();
            _impl->moves.clear();
            _impl->status = Status::InProgress;
            _impl->endReason = EndReason::None;
            _impl->whiteWon = false;
            _impl->blackWon = false;
            return false;
        }
    }

    return true;
}