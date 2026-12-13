#ifndef BOT_H
#define BOT_H

#include <string>

class Board;

// Selects uniformly at random from the legal moves available to a side.
class RandomBot
{
public:
    RandomBot();
    bool chooseMove(const Board& board, bool whiteSide,
                    std::string& moveFrom, std::string& moveTo) const;
};

#endif
