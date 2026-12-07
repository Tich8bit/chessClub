#pragma once

#include <memory>
#include <string>

class ChessClub;
class Match;

namespace match_protocol {

std::string buildProtocolText(const ChessClub &club, const Match &match);
std::string defaultProtocolFilePath(int matchId);
std::string saveMatchProtocol(const ChessClub &club, const Match &match, const std::string &customPath = {});

} // namespace match_protocol