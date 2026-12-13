#include "Bot.h"
#include "Board.h"
#include <cstdlib>
#include <ctime>
#include <utility>
#include <vector>

RandomBot::RandomBot()
{
    static bool seeded = false;
    if (!seeded)
    {
        std::srand(static_cast<unsigned int>(std::time(nullptr)));
        seeded = true;
    }
}

bool RandomBot::chooseMove(const Board& board, bool whiteSide,
                           std::string& moveFrom, std::string& moveTo) const
{
    std::vector<std::pair<std::string, std::string>> legalMoves;
    for (int fromRow = 0; fromRow < 8; ++fromRow)
        for (int fromCol = 0; fromCol < 8; ++fromCol)
        {
            const int piece = board.squares[fromRow][fromCol];
            if (piece == 0 || (piece > 0) != whiteSide) continue;
            const std::string from = {char('a' + fromCol), char('8' - fromRow)};
            for (int toRow = 0; toRow < 8; ++toRow)
                for (int toCol = 0; toCol < 8; ++toCol)
                {
                    const std::string to = {char('a' + toCol), char('8' - toRow)};
                    Board trial = board;
                    if (trial.movePiece(from, to, whiteSide, 5))
                        legalMoves.emplace_back(from, to);
                }
        }
    if (legalMoves.empty()) return false;
    const auto& choice = legalMoves[static_cast<std::size_t>(std::rand()) % legalMoves.size()];
    moveFrom = choice.first;
    moveTo = choice.second;
    return true;
}
