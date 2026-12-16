
#ifndef BOT_H
#define BOT_H

#include <string>

class Board;

// Minimax chess bot with Alpha-Beta Pruning.
class MinimaxBot
{
public:
    explicit MinimaxBot(int searchDepth = 3);

    bool chooseMove(const Board& board, bool whiteSide,
                    std::string& moveFrom, std::string& moveTo) const;

private:
    int searchDepth;
};

#endif
