#include "Bot.h"
#include "Board.h"
#include <map>
#include <random>
#include <sstream>
#include <algorithm>
#include <cstdlib>
#include <limits>
#include <vector>
#include <unordered_map>

namespace
{
    // How often each position has come up in the bot's game.
    std::map<std::string, int> seenPositions;

    std::map<std::string, std::vector<std::string>> buildBook()
    {
        const char *lines[] = {
            "e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1",                // Ruy Lopez
            "e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 c2c3 g8f6",                     // Italian
            "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3",                // Sicilian
            "d2d4 d7d5 c2c4 e7e6 b1c3 g8f6 c1g5 f8e7",                     // Queen's Gambit Declined
            "e2e4 e7e5 g1f3 b8c6 d2d4 e5d4 f3d4 g8f6 b1c3",                // Scotch Game
            "e2e4 e7e5 g1f3 b8c6 b1c3 g8f6 f1b5 f8b4",                     // Four Knights
            "e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 c8f5",                     // Caro-Kann
            "e2e4 e7e6 d2d4 d7d5 b1c3 f8b4 e4e5 c7c5",                     // French Defense
            "e2e4 d7d5 e4d5 d8d5 b1c3 d5a5 d2d4 g8f6",                     // Scandinavian
            "e2e4 d7d6 d2d4 g8f6 b1c3 g7g6 g1f3 f8g7",                     // Pirc Defense
            "d2d4 g8f6 c2c4 g7g6 b1c3 f8g7 e2e4 d7d6 g1f3",                // King's Indian
            "d2d4 d7d5 c2c4 c7c6 g1f3 g8f6 b1c3 d5c4 a2a4",                // Slav Defense
            "d2d4 g8f6 c2c4 e7e6 b1c3 f8b4 e2e3 e8g8 f1d3",                // Nimzo-Indian
            "d2d4 d7d5 g1f3 g8f6 c1f4 e7e6 e2e3 c7c5 c2c3",                // London System
            "c2c4 e7e5 b1c3 g8f6 g2g3 d7d5 c4d5 f6d5 f1g2",                // English Opening
            "d2d4 f7f5 c2c4 g8f6 g2g3 e7e6 f1g2 f8e7 g1f3",                // Dutch Defense
            "d2d4 g8f6 c2c4 c7c5 d4d5 e7e6 b1c3 e6d5 c4d5 d7d6 e2e4 g7g6", // Benoni Defense
            "d2d4 g8f6 c2c4 g7g6 b1c3 d7d5 c4d5 f6d5 e2e4 d5c3 b2c3",      // Grunfeld Defense
            "d2d4 g8f6 c2c4 e7e6 g2g3 d7d5 f1g2 f8e7 g1f3 e8g8 e1g1",      // Catalan Opening
            "d2d4 d7d5 c2c4 d5c4 g1f3 g8f6 e2e3 e7e6 f1c4 c7c5 e1g1",      // Queen's Gambit Accepted
            // ~1000 additional lines (generated, legality-checked).
#include "OpeningBookLines.inc"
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

    enum class BoundType
    {
        EXACT,      // The score is exact.
        LOWERBOUND, // The actual score is at least this value.
        UPPERBOUND  // The actual score is at most this value.
    };

    struct TTEntry
    {
        int depth;
        int score;
        int checkExtensionsLeft;
        BoundType bound;
        Board::Move bestMove;
        bool hasBestMove;
    };

    std::unordered_map<std::string, TTEntry> transpositionTable;

    constexpr int MAX_HEURISTIC_PLY = 128;
    struct KillerMove
    {
        int from = -1;
        int to = -1;
    };

    KillerMove killerMoves[MAX_HEURISTIC_PLY][2] = {};
    int historyScores[2][64][64] = {};

    int squareIndex(const std::string &square)
    {
        return (('8' - square[1]) * 8) + (square[0] - 'a');
    }

    int scoreToTT(int score, int ply)
    {
        if (score > MATE_SCORE - 10000)
            return score + ply;

        if (score < -MATE_SCORE + 10000)
            return score - ply;

        return score;
    }

    int scoreFromTT(int score, int ply)
    {
        if (score > MATE_SCORE - 10000)
            return score - ply;

        if (score < -MATE_SCORE + 10000)
            return score + ply;

        return score;
    }

    void storeTT(const std::string &key,
                 int depth,
                 int score,
                 int alphaOriginal,
                 int betaOriginal,
                 int checkExtensionsLeft,
                 int ply,
                 const Board::Move &bestMove,
                 bool hasBestMove)
    {
        if (depth <= 0)
            return;

        BoundType bound;

        if (score <= alphaOriginal)
            bound = BoundType::UPPERBOUND;
        else if (score >= betaOriginal)
            bound = BoundType::LOWERBOUND;
        else
            bound = BoundType::EXACT;

        auto it = transpositionTable.find(key);

        // Keep a deeper result when it has the same extension budget.
        if (it != transpositionTable.end() &&
            it->second.checkExtensionsLeft == checkExtensionsLeft &&
            it->second.depth > depth)
            return;

        // Limit memory usage.
        if (it == transpositionTable.end() &&
            transpositionTable.size() >= 500000)
        {
            transpositionTable.clear();
        }

        transpositionTable[key] = {
            depth,
            scoreToTT(score, ply),
            checkExtensionsLeft,
            bound,
            bestMove,
            hasBestMove};
    }

    constexpr int PIECE_VALUES[7] = {0, 100, 500, 320, 330, 900, 0};

    // Put forcing moves first so alpha-beta can prune more of the tree.
    void orderMoves(const Board &board, std::vector<Board::Move> &moves,
                    bool whiteTurn, int ply,
                    const Board::Move *preferredMove = nullptr)
    {
        std::stable_sort(moves.begin(), moves.end(), [&](const Board::Move &left, const Board::Move &right)
                         {
            auto isPreferred = [&](const Board::Move &move)
            {
                return preferredMove &&
                       move.from == preferredMove->from &&
                       move.to == preferredMove->to &&
                       move.promotionType == preferredMove->promotionType;
            };
            const bool leftPreferred = isPreferred(left);
            const bool rightPreferred = isPreferred(right);
            if (leftPreferred != rightPreferred)
                return leftPreferred;

            auto moveScore = [&](const Board::Move &move)
            {
                const int toCol = move.to[0] - 'a';
                const int toRow = '8' - move.to[1];
                const int fromCol = move.from[0] - 'a';
                const int fromRow = '8' - move.from[1];
                const int victim = std::abs(board.squares[toRow][toCol]);
                const int attacker = std::abs(board.squares[fromRow][fromCol]);
                const bool capture = victim != 0 ||
                                     (attacker == 1 && fromCol != toCol);
                const bool promotion = attacker == 1 && (toRow == 0 || toRow == 7);

                // TT move sorts first; all captures and promotions follow.
                if (capture || promotion)
                {
                    int tacticalScore = victim
                                            ? 10 * PIECE_VALUES[victim] - PIECE_VALUES[attacker]
                                            : 0;
                    if (promotion)
                        tacticalScore += PIECE_VALUES[move.promotionType] - PIECE_VALUES[1];
                    return 1000000 + tacticalScore;
                }

                const int from = squareIndex(move.from);
                const int to = squareIndex(move.to);
                const int heuristicPly = std::min(ply, MAX_HEURISTIC_PLY - 1);
                if (killerMoves[heuristicPly][0].from == from &&
                    killerMoves[heuristicPly][0].to == to)
                    return 900000;
                if (killerMoves[heuristicPly][1].from == from &&
                    killerMoves[heuristicPly][1].to == to)
                    return 800000;

                return historyScores[whiteTurn ? 0 : 1][from][to];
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

    // A pawn reaching the final rank must be considered tactical,
    // even when the promotion square is empty.
    bool isPromotionMove(const Board &board, const Board::Move &move)
    {
        const int fromCol = move.from[0] - 'a';
        const int fromRow = '8' - move.from[1];
        const int toRow = '8' - move.to[1];

        return std::abs(board.squares[fromRow][fromCol]) == 1 &&
               (toRow == 0 || toRow == 7);
    }

    // Detect ordinary captures and en passant.
    bool isCaptureMove(const Board &board, const Board::Move &move,
                       bool whiteTurn)
    {
        const int fromCol = move.from[0] - 'a';
        const int fromRow = '8' - move.from[1];
        const int toCol = move.to[0] - 'a';
        const int toRow = '8' - move.to[1];

        const int target = board.squares[toRow][toCol];

        // The destination contains an enemy piece.
        if (target != 0 && (target > 0) != whiteTurn)
            return true;

        // En passant: a pawn moves diagonally to an empty square.
        const int movingPiece = board.squares[fromRow][fromCol];

        return std::abs(movingPiece) == 1 &&
               fromCol != toCol &&
               target == 0;
    }

    void recordQuietCutoff(const Board &board, const Board::Move &move,
                           bool whiteTurn, int ply, int depth)
    {
        if (isCaptureMove(board, move, whiteTurn) || isPromotionMove(board, move))
            return;

        const int from = squareIndex(move.from);
        const int to = squareIndex(move.to);
        const int heuristicPly = std::min(ply, MAX_HEURISTIC_PLY - 1);

        if (killerMoves[heuristicPly][0].from != from ||
            killerMoves[heuristicPly][0].to != to)
        {
            killerMoves[heuristicPly][1] = killerMoves[heuristicPly][0];
            killerMoves[heuristicPly][0] = {from, to};
        }

        const int depthBonus = std::max(1, depth);
        int &historyScore = historyScores[whiteTurn ? 0 : 1][from][to];
        historyScore = std::min(500000, historyScore + depthBonus * depthBonus);
    }

    // Search captures and promotions beyond the normal search depth.
    // Scores are always evaluated from White's perspective.
    int quiescenceSearch(const Board &board,
                         bool whiteTurn,
                         int alpha,
                         int beta,
                         int ply,
                         int qply)
    {
        constexpr int MAX_Q_PLY = 12;

        if (board.isInsufficientMaterial())
            return 0;

        const bool inCheck = board.isKingChecked(whiteTurn);

        // Generate moves first to detect checkmate and stalemate.
        std::vector<Board::Move> legalMoves =
            board.getLegalMoves(whiteTurn);

        if (legalMoves.empty())
        {
            if (inCheck)
                return whiteTurn ? -MATE_SCORE + ply
                                 : MATE_SCORE - ply;

            return 0;
        }

        // Emergency limit to prevent very long tactical sequences.
        if (qply >= MAX_Q_PLY)
            return evaluateBoard(board);

        int bestScore;

        if (!inCheck)
        {
            // Stand-pat: assume neither side makes another capture.
            bestScore = evaluateBoard(board);

            if (whiteTurn)
            {
                if (bestScore >= beta)
                    return bestScore;

                alpha = std::max(alpha, bestScore);
            }
            else
            {
                if (bestScore <= alpha)
                    return bestScore;

                beta = std::min(beta, bestScore);
            }
        }
        else
        {
            // A checked king cannot stand pat: it must make a legal move.
            bestScore = whiteTurn
                            ? std::numeric_limits<int>::min()
                            : std::numeric_limits<int>::max();
        }

        orderMoves(board, legalMoves, whiteTurn, ply);

        for (const Board::Move &move : legalMoves)
        {
            // Outside check, only search captures and promotions.
            if (!inCheck &&
                !isCaptureMove(board, move, whiteTurn) &&
                !isPromotionMove(board, move))
            {
                continue;
            }

            Board nextBoard = board;

            if (!nextBoard.movePiece(
                    move.from,
                    move.to,
                    whiteTurn,
                    move.promotionType))
                continue;

            int score = quiescenceSearch(
                nextBoard,
                !whiteTurn,
                alpha,
                beta,
                ply + 1,
                qply + 1);

            if (whiteTurn)
            {
                bestScore = std::max(bestScore, score);
                alpha = std::max(alpha, bestScore);
            }
            else
            {
                bestScore = std::min(bestScore, score);
                beta = std::min(beta, bestScore);
            }

            if (beta <= alpha)
                break;
        }

        return bestScore;
    }

    // Minimax with Alpha-Beta Pruning.
    // Scores are always evaluated from White's perspective.

    int minimax(const Board &board,
                int depth,
                bool whiteTurn,
                int alpha,
                int beta,
                int ply,
                int checkExtensionsLeft)
    {
        const int originalAlpha = alpha;
        const int originalBeta = beta;

        if (board.isInsufficientMaterial())
            return 0;

        const bool inCheck = board.isKingChecked(whiteTurn);

        // Generate legal moves to detect checkmate and stalemate.
        std::vector<Board::Move> legalMoves =
            board.getLegalMoves(whiteTurn);

        if (legalMoves.empty())
        {
            if (inCheck)
                return whiteTurn ? -MATE_SCORE + ply
                                 : MATE_SCORE - ply;

            return 0; // Stalemate
        }

        // Probe the transposition table.
        const std::string key = board.positionKey(whiteTurn);
        Board::Move ttBestMove;
        bool hasTTBestMove = false;

        auto it = transpositionTable.find(key);
        if (it != transpositionTable.end())
        {
            const TTEntry &entry = it->second;
            if (entry.hasBestMove)
            {
                ttBestMove = entry.bestMove;
                hasTTBestMove = true;
            }

            if (depth > 0 && entry.depth >= depth &&
                entry.checkExtensionsLeft == checkExtensionsLeft)
            {
                const int cachedScore = scoreFromTT(entry.score, ply);

                if (entry.bound == BoundType::EXACT)
                    return cachedScore;

                if (entry.bound == BoundType::LOWERBOUND)
                    alpha = std::max(alpha, cachedScore);

                if (entry.bound == BoundType::UPPERBOUND)
                    beta = std::min(beta, cachedScore);

                if (alpha >= beta)
                    return cachedScore;
            }
        }

        // Stop searching at the horizon unless we can extend a check.
        if (depth == 0 && (!inCheck || checkExtensionsLeft <= 0))
        {
            return quiescenceSearch(
                board,
                whiteTurn,
                alpha,
                beta,
                ply,
                0);
        }

        orderMoves(board, legalMoves, whiteTurn, ply,
                   hasTTBestMove ? &ttBestMove : nullptr);

        int nextDepth = depth - 1;
        int nextExtensions = checkExtensionsLeft;

        // Extend the search by one ply to find a legal check evasion.
        if (depth == 0 && inCheck)
        {
            nextDepth = 0;
            nextExtensions--;
        }

        if (whiteTurn)
        {
            int bestScore = std::numeric_limits<int>::min();
            Board::Move bestMove;
            bool hasBestMove = false;

            for (const Board::Move &move : legalMoves)
            {
                Board nextBoard = board;

                if (!nextBoard.movePiece(
                        move.from, move.to, true, move.promotionType))
                    continue;

                int score = minimax(
                    nextBoard,
                    nextDepth,
                    false,
                    alpha,
                    beta,
                    ply + 1,
                    nextExtensions);

                if (score > bestScore)
                {
                    bestScore = score;
                    bestMove = move;
                    hasBestMove = true;
                }
                alpha = std::max(alpha, bestScore);

                if (beta <= alpha)
                {
                    recordQuietCutoff(board, move, whiteTurn, ply, depth);
                    break;
                }
            }

            storeTT(
                key,
                depth,
                bestScore,
                originalAlpha,
                originalBeta,
                checkExtensionsLeft,
                ply,
                bestMove,
                hasBestMove);

            return bestScore;
        }
        else
        {
            int bestScore = std::numeric_limits<int>::max();
            Board::Move bestMove;
            bool hasBestMove = false;

            for (const Board::Move &move : legalMoves)
            {
                Board nextBoard = board;

                if (!nextBoard.movePiece(
                        move.from, move.to, false, move.promotionType))
                    continue;

                int score = minimax(
                    nextBoard,
                    nextDepth,
                    true,
                    alpha,
                    beta,
                    ply + 1,
                    nextExtensions);

                if (score < bestScore)
                {
                    bestScore = score;
                    bestMove = move;
                    hasBestMove = true;
                }
                beta = std::min(beta, bestScore);

                if (beta <= alpha)
                {
                    recordQuietCutoff(board, move, whiteTurn, ply, depth);
                    break;
                }
            }

            storeTT(
                key,
                depth,
                bestScore,
                originalAlpha,
                originalBeta,
                checkExtensionsLeft,
                ply,
                bestMove,
                hasBestMove);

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

        Board::Move ttBestMove;
        bool hasTTBestMove = false;
        const auto ttEntry = transpositionTable.find(board.positionKey(whiteSide));
        if (ttEntry != transpositionTable.end() && ttEntry->second.hasBestMove)
        {
            ttBestMove = ttEntry->second.bestMove;
            hasTTBestMove = true;
        }
        orderMoves(board, candidates, whiteSide, 0,
                   hasTTBestMove ? &ttBestMove : nullptr);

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

                        // The repetition penalty is applied after the search, so work it out first
            // and shift the search window by it. This gives exactly the same result
            // as before, but lets alpha-beta prune the later root moves.
            const int penalty = 40 * seenPositions[nextBoard.positionKey(!whiteSide)];

            int rootAlpha = std::numeric_limits<int>::min();
            int rootBeta = std::numeric_limits<int>::max();

            if (foundMove)
            {
                if (whiteSide)
                    rootAlpha = bestScore + penalty; // White must beat bestScore after the penalty
                else
                    rootBeta = bestScore - penalty;  // Black must go below bestScore after the penalty
            }

            // Evaluate the position after the candidate move.
            int score = minimax(
                nextBoard,
                searchDepth - 1,
                !whiteSide,
                rootAlpha,
                rootBeta,
                1,
                1);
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