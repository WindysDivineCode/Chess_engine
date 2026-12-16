
#include "Bot.h"
#include "Board.h"
#include <map>
#include <random>
#include <sstream>
#include <algorithm>
#include <cstdlib>
#include <limits>
#include <vector>

namespace
{
    // How often each position has come up in the bot's game.
    std::map<std::string, int> seenPositions;

    std::map<std::string, std::vector<std::string>> buildBook()
    {
        const char *lines[] = {
            "e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1", // Ruy Lopez
            "e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 c2c3 g8f6",      // Italian
            "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3", // Sicilian
            "d2d4 d7d5 c2c4 e7e6 b1c3 g8f6 c1g5 f8e7",      // Queen's Gambit Declined
            "e2e4 e7e5 g1f3 b8c6 d2d4 e5d4 f3d4 g8f6 b1c3", // Scotch Game
            "e2e4 e7e5 g1f3 b8c6 b1c3 g8f6 f1b5 f8b4",      // Four Knights
            "e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 c8f5",      // Caro-Kann
            "e2e4 e7e6 d2d4 d7d5 b1c3 f8b4 e4e5 c7c5",      // French Defense
            "e2e4 d7d5 e4d5 d8d5 b1c3 d5a5 d2d4 g8f6",      // Scandinavian
            "e2e4 d7d6 d2d4 g8f6 b1c3 g7g6 g1f3 f8g7",      // Pirc Defense
            "d2d4 g8f6 c2c4 g7g6 b1c3 f8g7 e2e4 d7d6 g1f3", // King's Indian
            "d2d4 d7d5 c2c4 c7c6 g1f3 g8f6 b1c3 d5c4 a2a4", // Slav Defense
            "d2d4 g8f6 c2c4 e7e6 b1c3 f8b4 e2e3 e8g8 f1d3", // Nimzo-Indian
            "d2d4 d7d5 g1f3 g8f6 c1f4 e7e6 e2e3 c7c5 c2c3", // London System
            "c2c4 e7e5 b1c3 g8f6 g2g3 d7d5 c4d5 f6d5 f1g2", // English Opening
            "d2d4 f7f5 c2c4 g8f6 g2g3 e7e6 f1g2 f8e7 g1f3", // Dutch Defense
            "d2d4 g8f6 c2c4 c7c5 d4d5 e7e6 b1c3 e6d5 c4d5 d7d6 e2e4 g7g6", // Benoni Defense
            "d2d4 g8f6 c2c4 g7g6 b1c3 d7d5 c4d5 f6d5 e2e4 d5c3 b2c3", // Grunfeld Defense
            "d2d4 g8f6 c2c4 e7e6 g2g3 d7d5 f1g2 f8e7 g1f3 e8g8 e1g1", // Catalan Opening
            "d2d4 d7d5 c2c4 d5c4 g1f3 g8f6 e2e3 e7e6 f1c4 c7c5 e1g1" // Queen's Gambit Accepted
        };

        std::map<std::string, std::vector<std::string>> book;
        for (const char *line : lines)
        {
            Board board;
            bool white = true;
            std::istringstream moves(line);
            std::string move;
            while (moves >> move)
            {
                const std::string key = board.positionKey(white);
                if (!board.movePiece(move.substr(0, 2), move.substr(2, 2), white, 5))
                    break;
                book[key].push_back(move);
                white = !white;
            }
        }
        return book;
    }
    constexpr int MATE_SCORE = 1000000;

    constexpr int PIECE_VALUES[7] = {0, 100, 500, 320, 330, 900, 0};

    // Put forcing moves first so alpha-beta can prune more of the tree.
    void orderMoves(const Board &board, std::vector<Board::Move> &moves)
    {
        std::stable_sort(moves.begin(), moves.end(), [&](const Board::Move &left, const Board::Move &right)
                         {
            auto moveScore = [&](const Board::Move &move)
            {
                const int toCol = move.to[0] - 'a';
                const int toRow = '8' - move.to[1];
                const int fromCol = move.from[0] - 'a';
                const int fromRow = '8' - move.from[1];
                const int victim = std::abs(board.squares[toRow][toCol]);
                const int attacker = std::abs(board.squares[fromRow][fromCol]);
                int score = victim ? 10 * PIECE_VALUES[victim] - PIECE_VALUES[attacker] : 0;
                if (attacker == 1 && (toRow == 0 || toRow == 7))
                    score += PIECE_VALUES[move.promotionType] - PIECE_VALUES[1];
                return score;
            };
            return moveScore(left) > moveScore(right); });
    }

    // Piece-square tables, in centipawns, from White's side.
    // Row 0 is rank 8, matching board.squares. Black uses them mirrored.
    constexpr int PAWN_TABLE[8][8] = {
        {0, 0, 0, 0, 0, 0, 0, 0},
        {50, 50, 50, 50, 50, 50, 50, 50},
        {10, 10, 20, 30, 30, 20, 10, 10},
        {5, 5, 10, 25, 25, 10, 5, 5},
        {0, 0, 0, 20, 20, 0, 0, 0},
        {5, -5, -10, 0, 0, -10, -5, 5},
        {5, 10, 10, -20, -20, 10, 10, 5},
        {0, 0, 0, 0, 0, 0, 0, 0}};

    constexpr int ROOK_TABLE[8][8] = {
        {0, 0, 0, 0, 0, 0, 0, 0},
        {5, 10, 10, 10, 10, 10, 10, 5},
        {-5, 0, 0, 0, 0, 0, 0, -5},
        {-5, 0, 0, 0, 0, 0, 0, -5},
        {-5, 0, 0, 0, 0, 0, 0, -5},
        {-5, 0, 0, 0, 0, 0, 0, -5},
        {-5, 0, 0, 0, 0, 0, 0, -5},
        {0, 0, 0, 5, 5, 0, 0, 0}};

    constexpr int KNIGHT_TABLE[8][8] = {
        {-50, -40, -30, -30, -30, -30, -40, -50},
        {-40, -20, 0, 0, 0, 0, -20, -40},
        {-30, 0, 10, 15, 15, 10, 0, -30},
        {-30, 5, 15, 20, 20, 15, 5, -30},
        {-30, 0, 15, 20, 20, 15, 0, -30},
        {-30, 5, 10, 15, 15, 10, 5, -30},
        {-40, -20, 0, 5, 5, 0, -20, -40},
        {-50, -40, -30, -30, -30, -30, -40, -50}};

    constexpr int BISHOP_TABLE[8][8] = {
        {-20, -10, -10, -10, -10, -10, -10, -20},
        {-10, 0, 0, 0, 0, 0, 0, -10},
        {-10, 0, 5, 10, 10, 5, 0, -10},
        {-10, 5, 5, 10, 10, 5, 5, -10},
        {-10, 0, 10, 10, 10, 10, 0, -10},
        {-10, 10, 10, 10, 10, 10, 10, -10},
        {-10, 5, 0, 0, 0, 0, 5, -10},
        {-20, -10, -10, -10, -10, -10, -10, -20}};

    constexpr int QUEEN_TABLE[8][8] = {
        {-20, -10, -10, -5, -5, -10, -10, -20},
        {-10, 0, 0, 0, 0, 0, 0, -10},
        {-10, 0, 5, 5, 5, 5, 0, -10},
        {-5, 0, 5, 5, 5, 5, 0, -5},
        {0, 0, 5, 5, 5, 5, 0, -5},
        {-10, 5, 5, 5, 5, 5, 0, -10},
        {-10, 0, 5, 0, 0, 0, 0, -10},
        {-20, -10, -10, -5, -5, -10, -10, -20}};

    // In the middlegame the king should stay sheltered.
    constexpr int KING_MIDDLE_TABLE[8][8] = {
        {-30, -40, -40, -50, -50, -40, -40, -30},
        {-30, -40, -40, -50, -50, -40, -40, -30},
        {-30, -40, -40, -50, -50, -40, -40, -30},
        {-30, -40, -40, -50, -50, -40, -40, -30},
        {-20, -30, -30, -40, -40, -30, -30, -20},
        {-10, -20, -20, -20, -20, -20, -20, -10},
        {20, 20, 0, 0, 0, 0, 20, 20},
        {20, 30, 10, 0, 0, 10, 30, 20}};

    // In the endgame the king should move to the centre.
    constexpr int KING_END_TABLE[8][8] = {
        {-50, -40, -30, -20, -20, -30, -40, -50},
        {-30, -20, -10, 0, 0, -10, -20, -30},
        {-30, -10, 20, 30, 30, 20, -10, -30},
        {-30, -10, 30, 40, 40, 30, -10, -30},
        {-30, -10, 30, 40, 40, 30, -10, -30},
        {-30, -10, 20, 30, 30, 20, -10, -30},
        {-30, -30, 0, 0, 0, 0, -30, -30},
        {-50, -30, -30, -30, -30, -30, -30, -50}};

    // Passed pawn bonus, indexed by how many ranks it has advanced.
    constexpr int PASSED_BONUS[7] = {0, 5, 10, 20, 35, 60, 100};

    // True if no enemy pawn can block or capture this pawn on its way.
    bool isPassedPawn(const Board &board, int row, int col, bool white)
    {
        const int enemyPawn = white ? -1 : 1;
        const int step = white ? -1 : 1;

        for (int r = row + step; r >= 0 && r < 8; r += step)
        {
            for (int c = std::max(0, col - 1); c <= std::min(7, col + 1); ++c)
            {
                if (board.squares[r][c] == enemyPawn)
                    return false;
            }
        }

        return true;
    }

    // Evaluate the board from White's perspective.
    // Positive = White advantage.
    // Negative = Black advantage.
    int evaluateBoard(const Board &board)
    {
        // Board encoding:
        // 1 = Pawn, 2 = Rook, 3 = Knight,
        // 4 = Bishop, 5 = Queen, 6 = King.

        // Index 0 is White, index 1 is Black.
        int pawnsOnFile[2][8] = {};
        int bishops[2] = {};
        int kingRow[2] = {-1, -1};
        int kingCol[2] = {-1, -1};
        int phase = 0; // 24 = all pieces on the board, 0 = only kings and pawns.

        // First pass: collect information needed by the positional terms.
        for (int row = 0; row < 8; ++row)
        {
            for (int col = 0; col < 8; ++col)
            {
                const int piece = board.squares[row][col];
                const int side = piece > 0 ? 0 : 1;

                switch (std::abs(piece))
                {
                case 1:
                    ++pawnsOnFile[side][col];
                    break;
                case 2:
                    phase += 2;
                    break;
                case 3:
                    phase += 1;
                    break;
                case 4:
                    phase += 1;
                    ++bishops[side];
                    break;
                case 5:
                    phase += 4;
                    break;
                case 6:
                    kingRow[side] = row;
                    kingCol[side] = col;
                    break;
                }
            }
        }

        phase = std::min(phase, 24);

        int score = 0;

        // Second pass: material and position of each piece.
        for (int row = 0; row < 8; ++row)
        {
            for (int col = 0; col < 8; ++col)
            {
                const int piece = board.squares[row][col];

                if (piece == 0)
                    continue;

                const bool white = piece > 0;
                const int side = white ? 0 : 1;
                const int type = std::abs(piece);
                const int tableRow = white ? row : 7 - row;

                int value = PIECE_VALUES[type];

                switch (type)
                {
                case 1:
                {
                    value += PAWN_TABLE[tableRow][col];

                    // Doubled pawns.
                    if (pawnsOnFile[side][col] > 1)
                        value -= 12;

                    // Isolated pawns.
                    const bool leftEmpty = col == 0 || pawnsOnFile[side][col - 1] == 0;
                    const bool rightEmpty = col == 7 || pawnsOnFile[side][col + 1] == 0;
                    if (leftEmpty && rightEmpty)
                        value -= 15;

                    // Passed pawns matter more as pieces come off.
                    if (isPassedPawn(board, row, col, white))
                    {
                        const int bonus = PASSED_BONUS[6 - std::min(tableRow, 6)];
                        value += bonus + bonus * (24 - phase) / 24;
                    }
                    break;
                }
                case 2:
                    value += ROOK_TABLE[tableRow][col];

                    // Rooks like open and half-open files.
                    if (pawnsOnFile[side][col] == 0)
                        value += pawnsOnFile[1 - side][col] == 0 ? 25 : 12;
                    break;
                case 3:
                    value += KNIGHT_TABLE[tableRow][col];
                    break;
                case 4:
                    value += BISHOP_TABLE[tableRow][col];
                    break;
                case 5:
                    value += QUEEN_TABLE[tableRow][col];
                    break;
                case 6:
                    // Blend the two king tables by game phase.
                    value += (KING_MIDDLE_TABLE[tableRow][col] * phase +
                              KING_END_TABLE[tableRow][col] * (24 - phase)) /
                             24;
                    break;
                }

                score += white ? value : -value;
            }
        }

        // Bishop pair.
        if (bishops[0] >= 2)
            score += 30;
        if (bishops[1] >= 2)
            score -= 30;

        // Pawn shield in front of each king, fading out toward the endgame.
        for (int side = 0; side < 2; ++side)
        {
            if (kingRow[side] < 0)
                continue;

            const int shieldRow = kingRow[side] + (side == 0 ? -1 : 1);
            const bool onBackRanks = side == 0 ? kingRow[side] >= 6 : kingRow[side] <= 1;

            if (!onBackRanks || shieldRow < 0 || shieldRow > 7)
                continue;

            int shield = 0;
            for (int c = std::max(0, kingCol[side] - 1); c <= std::min(7, kingCol[side] + 1); ++c)
            {
                if (board.squares[shieldRow][c] == (side == 0 ? 1 : -1))
                    shield += 10;
            }

            shield = shield * phase / 24;
            score += side == 0 ? shield : -shield;
        }

        return score;
    }

    // Minimax with Alpha-Beta Pruning.
    // Scores are always evaluated from White's perspective.
    int minimax(const Board &board,
                int depth,
                bool whiteTurn,
                int alpha,
                int beta,
                int ply)
    {
        // Draw due to insufficient material.
        if (board.isInsufficientMaterial())
            return 0;
        if (depth == 0 && !board.isKingChecked(whiteTurn))
            return evaluateBoard(board);
        // Generate all legal moves for the current player.
        std::vector<Board::Move> legalMoves =
            board.getLegalMoves(whiteTurn);
        orderMoves(board, legalMoves);

        // Handle checkmate and stalemate.
        if (legalMoves.empty())
        {
            if (board.isKingChecked(whiteTurn))
            {
                // The side to move has been checkmated.
                if (whiteTurn)
                    return -MATE_SCORE + ply;

                return MATE_SCORE - ply;
            }

            // Stalemate.
            return 0;
        }

        // Reached maximum search depth.
        if (depth == 0)
            return evaluateBoard(board);

        if (whiteTurn)
        {
            // White tries to maximize the score.
            int bestScore = std::numeric_limits<int>::min();

            for (const Board::Move &move : legalMoves)
            {
                // Create a separate board for simulation.
                Board nextBoard = board;

                if (!nextBoard.movePiece(
                        move.from,
                        move.to,
                        true,
                        move.promotionType))
                    continue;

                // Black plays next.
                int score = minimax(
                    nextBoard,
                    depth - 1,
                    false,
                    alpha,
                    beta,
                    ply + 1);

                bestScore = std::max(bestScore, score);

                alpha = std::max(alpha, bestScore);

                // Alpha-Beta Pruning.
                if (beta <= alpha)
                    break;
            }

            return bestScore;
        }
        else
        {
            // Black tries to minimize the score.
            int bestScore = std::numeric_limits<int>::max();

            for (const Board::Move &move : legalMoves)
            {
                Board nextBoard = board;

                if (!nextBoard.movePiece(
                        move.from,
                        move.to,
                        false,
                        move.promotionType))
                    continue;

                // White plays next.
                int score = minimax(
                    nextBoard,
                    depth - 1,
                    true,
                    alpha,
                    beta,
                    ply + 1);

                bestScore = std::min(bestScore, score);

                beta = std::min(beta, bestScore);

                // Alpha-Beta Pruning.
                if (beta <= alpha)
                    break;
            }

            return bestScore;
        }
    }
}

// Constructor.
MinimaxBot::MinimaxBot(int searchDepth)
    : searchDepth(std::max(1, searchDepth))
{
}

// Choose the best move using Minimax.
bool MinimaxBot::chooseMove(const Board &board,
                            bool whiteSide,
                            std::string &moveFrom,
                            std::string &moveTo) const
{
    std::vector<Board::Move> legalMoves =
        board.getLegalMoves(whiteSide);

    // Keep queen promotions because the existing interface
    // returns only the starting and destination squares.
    std::vector<Board::Move> candidates;

    for (const Board::Move &move : legalMoves)
    {
        if (move.promotionType == 5)
            candidates.push_back(move);
    }

    orderMoves(board, candidates);

    if (candidates.empty())
        return false;

    int bestScore = whiteSide
                        ? std::numeric_limits<int>::min()
                        : std::numeric_limits<int>::max();

    bool foundMove = false;
    if (board.positionKey(whiteSide) == Board().positionKey(true))
        seenPositions.clear(); // new game
    ++seenPositions[board.positionKey(whiteSide)];
    
    static const auto book = buildBook();
    static std::mt19937 rng(std::random_device{}());

    const auto entry = book.find(board.positionKey(whiteSide));
    if (entry != book.end())
    {
        std::uniform_int_distribution<size_t> pick(0, entry->second.size() - 1);
        const std::string move = entry->second[pick(rng)];
        moveFrom = move.substr(0, 2);
        moveTo = move.substr(2, 2);
        return true;
    }

    for (const Board::Move &move : candidates)
    {
        // Simulate the candidate move on a board copy.
        Board nextBoard = board;

        if (!nextBoard.movePiece(
                move.from,
                move.to,
                whiteSide,
                move.promotionType))
            continue;

        // Evaluate the position after the candidate move.
        int score = minimax(
            nextBoard,
            searchDepth - 1,
            !whiteSide,
            std::numeric_limits<int>::min(),
            std::numeric_limits<int>::max(),
            1);
        const int penalty = 40 * seenPositions[nextBoard.positionKey(!whiteSide)];
        score += whiteSide ? -penalty : penalty;

        // White chooses the highest score.
        // Black chooses the lowest score.
        if (!foundMove ||
            (whiteSide && score > bestScore) ||
            (!whiteSide && score < bestScore))
        {
            bestScore = score;

            moveFrom = move.from;
            moveTo = move.to;

            foundMove = true;
        }
    }
    if (foundMove)
    {
        Board after = board;
        after.movePiece(moveFrom, moveTo, whiteSide, 5);
        ++seenPositions[after.positionKey(!whiteSide)];
    }

    return foundMove;
}
