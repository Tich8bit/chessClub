#include "gameDialogHelpers.h"

#include <algorithm>

#include "chessgame.h"

namespace game_dialog_helpers {

int initialSecondsForControl(Tournament::TimeControl control)
{
    using enum Tournament::TimeControl;
    switch (control) {
    case Blitz:   return 3 * 60;
    case Rapid:   return 10 * 60;
    case Classic: return 30 * 60;
    }
    return 10 * 60;
}

QString formatSeconds(int seconds)
{
    const int clamped = std::max(0, seconds);
    const int mins = clamped / 60;
    const int secs = clamped % 60;
    return QStringLiteral("%1:%2")
        .arg(mins, 2, 10, QChar('0'))
        .arg(secs, 2, 10, QChar('0'));
}

QString controlLabel(Tournament::TimeControl control)
{
    using enum Tournament::TimeControl;
    switch (control) {
    case Blitz:   return QStringLiteral("Блиц");
    case Rapid:   return QStringLiteral("Рапид");
    case Classic: return QStringLiteral("Классика");
    }
    return QStringLiteral("Рапид");
}

QString squareName(int square)
{
    if (square < 0 || square >= 64) {
        return QString();
    }
    return QString(QChar('a' + (square % 8))) + QString::number((square / 8) + 1);
}

int squareIndex(const QString &name)
{
    if (name.size() < 2) {
        return -1;
    }
    const int file = name[0].toLatin1() - 'a';
    const int rank = name[1].toLatin1() - '1';
    if (file < 0 || file > 7 || rank < 0 || rank > 7) {
        return -1;
    }
    return rank * 8 + file;
}

std::shared_ptr<ChessGame> buildReplayGame(const ChessGame &sourceGame, int ply)
{
    auto replay = std::make_shared<ChessGame>();
    const auto &history = sourceGame.history();
    const int limit = std::min(ply, static_cast<int>(history.size()));
    for (int i = 0; i < limit; ++i) {
        replay->makeMove(history[i]);
    }
    return replay;
}

std::pair<int, int> lastMoveSquares(const std::vector<std::string> &history, int ply)
{
    if (ply <= 0 || ply > static_cast<int>(history.size())) {
        return {-1, -1};
    }
    const QString last = QString::fromStdString(history[static_cast<size_t>(ply - 1)]);
    return {squareIndex(last.left(2)), squareIndex(last.mid(2, 2))};
}

} // namespace game_dialog_helpers