#pragma once

#include <string>

class chessClub;
class Match;

namespace match_protocol {

std::string buildProtocolText(const chessClub &club, const Match &match);
std::string defaultProtocolFilePath(int matchId);
std::string saveMatchProtocol(const chessClub &club, const Match &match, const std::string &customPath = {});

} // namespace match_protocol