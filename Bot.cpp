#include "Bot.h"
#include "Board.h"
#include <cstdlib>
#include <ctime>
#include <vector>

// Seed the shared pseudo-random generator once for move selection.
RandomBot::RandomBot()
{
    static bool seeded = false;
    if (!seeded)
    {
        std::srand(static_cast<unsigned int>(std::time(nullptr)));
        seeded = true;
    }
}

// Choose a uniformly random legal move. Promotion moves use a queen because
// this interface returns only the move endpoints, not a promotion choice.
bool RandomBot::chooseMove(const Board& board, bool whiteSide,
                           std::string& moveFrom, std::string& moveTo) const
{
    std::vector<Board::Move> legalMoves;
    for (const Board::Move& move : board.getLegalMoves(whiteSide))
        // getLegalMoves returns four variants for a promotion square; keep the
        // queen variant so the bot makes one choice per destination.
        if (move.promotionType == 5)
            legalMoves.push_back(move);
    if (legalMoves.empty()) return false;
    const auto& choice = legalMoves[static_cast<std::size_t>(std::rand()) % legalMoves.size()];
    moveFrom = choice.from;
    moveTo = choice.to;
    return true;
}
