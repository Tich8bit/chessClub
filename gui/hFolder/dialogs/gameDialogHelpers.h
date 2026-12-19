#pragma once

#include <QString>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "tournament.h"

class ChessGame;

namespace game_dialog_helpers {

int initialSecondsForControl(Tournament::TimeControl control);
QString formatSeconds(int seconds);
QString controlLabel(Tournament::TimeControl control);

QString squareName(int square);
int squareIndex(const QString &name);

std::shared_ptr<ChessGame> buildReplayGame(const ChessGame &sourceGame, int ply);
std::pair<int, int> lastMoveSquares(const std::vector<std::string> &history, int ply);

} // namespace game_dialog_helpers