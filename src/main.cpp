#include <iostream>

#include "chessClub.h"

int main()
{
    chessClub club("Гамбит");
    std::cout << "Клуб: " << club.getName()
              << ", игроков: " << club.getPlayers().size() << "\n";
    return 0;
}