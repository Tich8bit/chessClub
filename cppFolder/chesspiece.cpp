#include "chesspiece.h"

#include <cctype>

bool ChessPiece::isEmpty() const
{
    return color == PieceColor::None || type == PieceType::None;
}

char ChessPiece::toChar() const
{
    if (isEmpty()) {
        return '.';
    }

    char ch = '?';
    using enum PieceType;
    switch (type) {
    case Pawn:   ch = 'p'; break;
    case Knight: ch = 'n'; break;
    case Bishop: ch = 'b'; break;
    case Rook:   ch = 'r'; break;
    case Queen:  ch = 'q'; break;
    case King:   ch = 'k'; break;
    case None:   return '.';
    }

    return color == PieceColor::White
               ? static_cast<char>(std::toupper(static_cast<unsigned char>(ch)))
               : ch;
}

ChessPiece ChessPiece::fromChar(char c)
{
    if (c == '.' || c == '\0') {
        return {};
    }

    const bool white = std::isupper(static_cast<unsigned char>(c)) != 0;
    const auto lower = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

    PieceType t = PieceType::None;
    switch (lower) {
    case 'p': t = PieceType::Pawn; break;
    case 'n': t = PieceType::Knight; break;
    case 'b': t = PieceType::Bishop; break;
    case 'r': t = PieceType::Rook; break;
    case 'q': t = PieceType::Queen; break;
    case 'k': t = PieceType::King; break;
    default:  return {};
    }

    return {white ? PieceColor::White : PieceColor::Black, t};
}