#include <iostream>

#include "chessClub.h"

int main()
{
    ChessClub club("Гамбит");
    std::cout << "Клуб: " << club.getName()
              << ", игроков: " << club.getPlayerCount() << "\n";
    return 0;
}