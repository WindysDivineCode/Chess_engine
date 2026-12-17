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

    // Remembers the position after the bot's last move, so the next call can
    // tell whether it continues the same game or starts a new one.
    Board lastBoardAfterBotMove;
    std::string lastKeyAfterBotMove;
    bool haveLastBoard = false;

    // Positions on the line currently being searched (the ancestors of the
    // node being examined). Used to detect repetitions inside the search.
    std::vector<std::string> searchPath;
    bool searchingAsWhite = true;

    // A repetition inside the search is scored as a draw, from the bot's view:
    // slightly worse than equal, so the bot prefers to play on when level
    // but still takes a draw when it is worse.
    constexpr int REPEAT_CONTEMPT = 10;
    // Small nudge at the root against returning to a position already seen in
    // the game (per earlier occurrence). It only breaks ties between moves.
    constexpr int REPEAT_TIEBREAK = 15;

    // Turn the coordinate-move opening lines into a position-to-move lookup.
    // Each key includes whose turn it is, so identical piece layouts with
    // different sides to move remain distinct.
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

    // Map algebraic coordinates (a8 = 0, h1 = 63) to the heuristic arrays.
    int squareIndex(const std::string &square)
    {
        return (('8' - square[1]) * 8) + (square[0] - 'a');
    }

    // Mate scores are relative to the current search ply. Normalize them when
    // caching so the same position can reuse its score from a different ply.
    int scoreToTT(int score, int ply)
    {
        if (score > MATE_SCORE - 10000)
            return score + ply;

        if (score < -MATE_SCORE + 10000)
            return score - ply;

        return score;
    }

    // Restore a cached mate score to the current node's ply before using it.
    int scoreFromTT(int score, int ply)
    {
        if (score > MATE_SCORE - 10000)
            return score - ply;

        if (score < -MATE_SCORE + 10000)
            return score + ply;

        return score;
    }

    // Save a search result together with its bound type, depth and best move.
    // Alpha/beta cutoffs produce bounds; only scores inside the original
    // window are exact values.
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
    // Every move is scored once, then the list is sorted by those scores.
    void orderMoves(const Board &board, std::vector<Board::Move> &moves,
                    bool whiteTurn, int ply,
                    const Board::Move *preferredMove = nullptr)
    {
        if (moves.size() < 2)
            return;

        const int heuristicPly = std::min(ply, MAX_HEURISTIC_PLY - 1);

        std::vector<std::pair<int, int>> order; // (score, original index)
        order.reserve(moves.size());

        for (size_t i = 0; i < moves.size(); ++i)
        {
            const Board::Move &move = moves[i];
            int score;

            if (preferredMove &&
                move.from == preferredMove->from &&
                move.to == preferredMove->to &&
                move.promotionType == preferredMove->promotionType)
            {
                // The transposition-table move is tried first.
                score = 2000000;
            }
            else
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

                if (capture || promotion)
                {
                    // Captures and promotions follow, best victim/attacker first.
                    int tacticalScore = victim
                                            ? 10 * PIECE_VALUES[victim] - PIECE_VALUES[attacker]
                                            : 0;
                    if (promotion)
                        tacticalScore += PIECE_VALUES[move.promotionType] - PIECE_VALUES[1];
                    score = 1000000 + tacticalScore;
                }
                else
                {
                    const int from = squareIndex(move.from);
                    const int to = squareIndex(move.to);

                    if (killerMoves[heuristicPly][0].from == from &&
                        killerMoves[heuristicPly][0].to == to)
                        score = 900000;
                    else if (killerMoves[heuristicPly][1].from == from &&
                             killerMoves[heuristicPly][1].to == to)
                        score = 800000;
                    else
                        score = historyScores[whiteTurn ? 0 : 1][from][to];
                }
            }

            order.emplace_back(score, static_cast<int>(i));
        }

        // Highest score first; equal scores keep their original order.
        std::sort(order.begin(), order.end(),
                  [](const std::pair<int, int> &left, const std::pair<int, int> &right)
                  {
                      if (left.first != right.first)
                          return left.first > right.first;
                      return left.second < right.second;
                  });

        std::vector<Board::Move> sorted;
        sorted.reserve(moves.size());
        for (const auto &entry : order)
            sorted.push_back(std::move(moves[entry.second]));

        moves = std::move(sorted);
    }

    // Piece-square tables, in centipawns, from White's side.
    // Row 0 is rank 8, matching board.squares. Black uses them mirrored.
    constexpr int PAWN_TABLE[8][8] = {
        {0, 0, 0, 0, 0, 0, 0, 0},
        {50, 50, 50, 50, 50, 50, 50, 50},
        {8, 10, 20, 30, 30, 20, 10, 8},
        {5, 5, 10, 25, 25, 10, 5, 5},
        {0, 0, 0, 18, 18, 0, 0, 0},
        {5, -5, -10, 0, 0, -10, -5, 5},
        {5, 10, 10, -20, -20, 10, 10, 5},
        {0, 0, 0, 0, 0, 0, 0, 0}};

    constexpr int ROOK_TABLE[8][8] = {
        {0, 0, 0, 0, 0, 0, 0, 0},
        {5, 8, 8, 8, 8, 8, 8, 5},
        {-5, 0, 0, 0, 0, 0, 0, -5},
        {-5, 0, 0, 0, 0, 0, 0, -5},
        {-5, 0, 0, 0, 0, 0, 0, -5},
        {-5, 0, 0, 0, 0, 0, 0, -5},
        {-5, 0, 0, 0, 0, 0, 0, -5},
        {0, 0, 0, 3, 3, 0, 0, 0}};

    constexpr int KNIGHT_TABLE[8][8] = {
        {-50, -40, -30, -30, -30, -30, -40, -50},
        {-40, -20, 0, 0, 0, 0, -20, -40},
        {-30, 0, 10, 15, 15, 10, 0, -30},
        {-30, 5, 15, 18, 18, 15, 5, -30},
        {-30, 0, 15, 18, 18, 15, 0, -30},
        {-30, 5, 10, 15, 15, 10, 5, -30},
        {-40, -20, 0, 5, 5, 0, -20, -40},
        {-50, -40, -30, -30, -30, -30, -40, -50}};

    constexpr int BISHOP_TABLE[8][8] = {
        {-20, -10, -10, -10, -10, -10, -10, -20},
        {-10, 0, 0, 0, 0, 0, 0, -10},
        {-10, 0, 5, 10, 10, 5, 0, -10},
        {-10, 5, 5, 10, 10, 5, 5, -10},
        {-10, 0, 10, 10, 10, 10, 0, -10},
        {-10, 8, 10, 10, 10, 10, 8, -10},
        {-10, 5, 0, 0, 0, 0, 5, -10},
        {-20, -10, -10, -10, -10, -10, -10, -20}};

    constexpr int QUEEN_TABLE[8][8] = {
        {-20, -10, -10, -5, -5, -10, -10, -20},
        {-10, 0, 0, 0, 0, 0, 0, -10},
        {-10, 0, 5, 5, 5, 5, 0, -10},
        {-5, 0, 5, 5, 5, 5, 0, -5},
        {0, 0, 5, 5, 5, 5, 0, -5},
        {-10, 4, 5, 5, 5, 4, 0, -10},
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
        {20, 30, 50, 0, 0, 10, 60, 20}};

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

        // ---- Mobility ----------------------------------------------------
        // Centipawns per reachable square. The base is a typical square count, so
        // a piece with average freedom scores zero and the piece values above stay
        // calibrated; only cramped or unusually active pieces move the score.
        constexpr int KNIGHT_MOB_WEIGHT = 4, KNIGHT_MOB_BASE = 4;
        constexpr int BISHOP_MOB_WEIGHT = 4, BISHOP_MOB_BASE = 6;
        constexpr int ROOK_MOB_WEIGHT = 2, ROOK_MOB_BASE = 7;
        constexpr int QUEEN_MOB_WEIGHT = 1, QUEEN_MOB_BASE = 10;

        // ---- King safety -------------------------------------------------
        // How much each attacking piece type adds to the king-zone danger,
        // indexed by piece type (2 = rook ... 5 = queen).
        constexpr int KING_ATTACK_WEIGHT[7] = {0, 0, 3, 2, 2, 5, 0};
        constexpr int KING_ATTACK_SCALE = 2;
        constexpr int KING_ATTACK_CAP = 150;
        constexpr int OPEN_FILE_NEAR_KING = 20; // no pawns of either colour
        constexpr int HALF_OPEN_NEAR_KING = 10; // none of the king's own pawns

        // ---- Tempo and endgame mop-up ---------------------------------------
        constexpr int TEMPO_BONUS = 10;
        constexpr int MOPUP_MIN_LEAD = 300;   // winner must be at least this far ahead
        constexpr int MOPUP_MAX_LOSER = 330;  // loser has at most one minor piece
        constexpr int MOPUP_EDGE_WEIGHT = 10; // per step the loser's king is from the centre
        constexpr int MOPUP_CLOSE_WEIGHT = 4; // per step the kings have moved closer

        constexpr int KNIGHT_STEPS[8][2] = {
            {-2, -1}, {-2, 1}, {-1, -2}, {-1, 2}, {1, -2}, {1, 2}, {2, -1}, {2, 1}};
        constexpr int DIAGONALS[4][2] = {{-1, -1}, {-1, 1}, {1, -1}, {1, 1}};
        constexpr int STRAIGHTS[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};

        // Pawns want to advance in the endgame; blended with PAWN_TABLE by phase.
        constexpr int PAWN_END_TABLE[8][8] = {
            {0, 0, 0, 0, 0, 0, 0, 0},
            {40, 40, 40, 40, 40, 40, 40, 40},
            {25, 25, 25, 25, 25, 25, 25, 25},
            {15, 15, 15, 15, 15, 15, 15, 15},
            {8, 8, 8, 8, 8, 8, 8, 8},
            {3, 3, 3, 3, 3, 3, 3, 3},
            {0, 0, 0, 0, 0, 0, 0, 0},
            {0, 0, 0, 0, 0, 0, 0, 0}};

        constexpr int BACKWARD_PAWN_PENALTY = 10;
        constexpr int KNIGHT_OUTPOST_BONUS = 20;
        constexpr int ROOK_7TH_BONUS = 15;
        constexpr int ROOK_7TH_KING_BONUS = 10; // enemy king still on its back rank
        constexpr int CONNECTED_ROOKS_BONUS = 12;
        constexpr int BAD_BISHOP_WEIGHT = 3;     // per own pawn on the bishop's colour (beyond 4)
        constexpr int KING_ATTACK_VALUE = 20000; // a king is never the "cheaper" attacker

        // Every square each side attacks: how many pieces hit it, and the value of
        // the cheapest one. Filled while the pieces are scanned, then used by the
        // threat term. Zero-initialise it with `AttackMap attacks{};`.
        struct AttackMap
        {
            unsigned char count[2][8][8];
            short cheapest[2][8][8];

            void add(int side, int r, int c, int attackerValue)
            {
                if (count[side][r][c] == 0 || attackerValue < cheapest[side][r][c])
                    cheapest[side][r][c] = static_cast<short>(attackerValue);
                if (count[side][r][c] < 255)
                    ++count[side][r][c];
            }
        };

        // No friendly pawn beside or behind on an adjacent file, and the square in
        // front is controlled by an enemy pawn: the pawn can never be supported
        // forward and is a permanent target.
        bool isBackwardPawn(const Board &board, int row, int col, bool white)
        {
            const int own = white ? 1 : -1;
            const int fwd = white ? -1 : 1;

            for (int dc = -1; dc <= 1; dc += 2)
            {
                const int c = col + dc;
                if (c < 0 || c > 7)
                    continue;
                for (int r = row; r >= 0 && r < 8; r -= fwd)
                {
                    if (board.squares[r][c] == own)
                        return false;
                }
            }

            const int attackRow = row + 2 * fwd;
            if (attackRow < 0 || attackRow > 7)
                return false;

            for (int dc = -1; dc <= 1; dc += 2)
            {
                const int c = col + dc;
                if (c >= 0 && c <= 7 && board.squares[attackRow][c] == -own)
                    return true;
            }
            return false;
        }

        // +1 if the first piece behind the pawn on its file is a friendly rook,
        // -1 if it is an enemy rook, otherwise 0.
        int rookBehind(const Board &board, int row, int col, bool white)
        {
            const int back = white ? 1 : -1;
            for (int r = row + back; r >= 0 && r < 8; r += back)
            {
                const int p = board.squares[r][col];
                if (p == 0)
                    continue;
                if (std::abs(p) == 2)
                    return (p > 0) == white ? 1 : -1;
                return 0;
            }
            return 0;
        }

        // A square on the 4th-6th rank (from the owner's side) that a friendly
        // pawn protects and that no enemy pawn can ever attack.
        bool isOutpost(const Board &board, int row, int col, bool white)
        {
            const int own = white ? 1 : -1;
            const int fwd = white ? -1 : 1;
            const int tableRow = white ? row : 7 - row;

            if (tableRow < 2 || tableRow > 4)
                return false;

            bool supported = false;
            for (int dc = -1; dc <= 1; dc += 2)
            {
                const int c = col + dc;
                if (c >= 0 && c <= 7 && board.squares[row - fwd][c] == own)
                    supported = true;
            }
            if (!supported)
                return false;

            for (int dc = -1; dc <= 1; dc += 2)
            {
                const int c = col + dc;
                if (c < 0 || c > 7)
                    continue;
                for (int r = row + fwd; r >= 0 && r < 8; r += fwd)
                {
                    if (board.squares[r][c] == -own)
                        return false;
                }
            }
            return true;
        }

        // Two rooks on the same rank or file with nothing between them.
        bool rooksConnected(const Board &board, int r1, int c1, int r2, int c2)
        {
            if (r1 != r2 && c1 != c2)
                return false;

            const int dr = (r2 > r1) - (r2 < r1);
            const int dc = (c2 > c1) - (c2 < c1);
            for (int r = r1 + dr, c = c1 + dc; r != r2 || c != c2; r += dr, c += dc)
            {
                if (board.squares[r][c] != 0)
                    return false;
            }
            return true;
        }

        struct Reach
        {
            int squares = 0;  // squares the piece can move to or capture on
            int zoneHits = 0; // how many of those lie next to the enemy king
        };

        inline bool inKingZone(int r, int c, int zoneRow, int zoneCol)
        {
            return std::abs(r - zoneRow) <= 1 && std::abs(c - zoneCol) <= 1;
        }

        // Ray scan for bishops, rooks and queens. A ray stops at the first piece:
        // an enemy piece can be captured (counted), an own piece blocks but is
        // still recorded as defended.
        void scanRays(const Board &board, int row, int col, bool white,
                      const int dirs[4][2], int zoneRow, int zoneCol, Reach &reach,
                      AttackMap &attacks, int side, int attackerValue)
        {
            for (int d = 0; d < 4; ++d)
            {
                const int dr = dirs[d][0];
                const int dc = dirs[d][1];
                int r = row + dr;
                int c = col + dc;

                while (r >= 0 && r < 8 && c >= 0 && c < 8)
                {
                    const int target = board.squares[r][c];

                    attacks.add(side, r, c, attackerValue);

                    if (target != 0 && (target > 0) == white)
                        break;

                    ++reach.squares;
                    if (inKingZone(r, c, zoneRow, zoneCol))
                        ++reach.zoneHits;

                    if (target != 0)
                        break;

                    r += dr;
                    c += dc;
                }
            }
        }

        // Add a knight's attacked squares to the shared attack map and count its
        // available moves and attacks into the opposing king's zone.
        void scanKnight(const Board &board, int row, int col, bool white,
                        int zoneRow, int zoneCol, Reach &reach,
                        AttackMap &attacks, int side, int attackerValue)
        {
            for (int i = 0; i < 8; ++i)
            {
                const int r = row + KNIGHT_STEPS[i][0];
                const int c = col + KNIGHT_STEPS[i][1];

                if (r < 0 || r > 7 || c < 0 || c > 7)
                    continue;

                attacks.add(side, r, c, attackerValue);

                const int target = board.squares[r][c];
                if (target != 0 && (target > 0) == white)
                    continue;

                ++reach.squares;
                if (inKingZone(r, c, zoneRow, zoneCol))
                    ++reach.zoneHits;
            }
        }

        // Evaluate the board from White's perspective.
        // Positive = White advantage.
        // Negative = Black advantage.
        int evaluateBoard(const Board &board, bool whiteTurn)
        {
            // Board encoding:
            // 1 = Pawn, 2 = Rook, 3 = Knight,
            // 4 = Bishop, 5 = Queen, 6 = King.

            // Index 0 is White, index 1 is Black.
            int pawnsOnFile[2][8] = {};
            int pawnsOnColor[2][2] = {}; // own pawns on dark / light squares
            int counts[2][7] = {};       // pieces of each type per side
            int rookRow[2][2] = {}, rookCol[2][2] = {};
            int bishopColor[2] = {}; // colour of a side's (last) bishop
            int bishops[2] = {};
            int kingRow[2] = {-1, -1};
            int kingCol[2] = {-1, -1};
            int phase = 0;        // 24 = all pieces on the board, 0 = only kings and pawns.
            int material[2] = {}; // non-king material per side, for the mop-up term
            int pawnCount[2] = {};
            AttackMap attacks{};

            // First pass: collect information needed by the positional terms.
            for (int row = 0; row < 8; ++row)
            {
                for (int col = 0; col < 8; ++col)
                {
                    const int piece = board.squares[row][col];
                    const int side = piece > 0 ? 0 : 1;

                    material[side] += PIECE_VALUES[std::abs(piece)];
                    ++counts[side][std::abs(piece)];

                    switch (std::abs(piece))
                    {
                    case 1:
                    {
                        ++pawnsOnFile[side][col];
                        ++pawnCount[side];
                        ++pawnsOnColor[side][(row + col) & 1];

                        // Squares this pawn attacks.
                        const int attackRow = row + (side == 0 ? -1 : 1);
                        if (attackRow >= 0 && attackRow < 8)
                        {
                            if (col > 0)
                                attacks.add(side, attackRow, col - 1, PIECE_VALUES[1]);
                            if (col < 7)
                                attacks.add(side, attackRow, col + 1, PIECE_VALUES[1]);
                        }
                        break;
                    }
                    case 2:
                    {
                        phase += 2;
                        const int i = counts[side][2] - 1;
                        if (i < 2)
                        {
                            rookRow[side][i] = row;
                            rookCol[side][i] = col;
                        }
                        break;
                    }
                    case 3:
                        phase += 1;
                        break;
                    case 4:
                        phase += 1;
                        ++bishops[side];
                        bishopColor[side] = (row + col) & 1;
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

            // Squares each king attacks (so a piece it guards counts as defended).
            for (int side = 0; side < 2; ++side)
            {
                if (kingRow[side] < 0)
                    continue;
                for (int dr = -1; dr <= 1; ++dr)
                {
                    for (int dc = -1; dc <= 1; ++dc)
                    {
                        const int r = kingRow[side] + dr;
                        const int c = kingCol[side] + dc;
                        if ((dr != 0 || dc != 0) && r >= 0 && r < 8 && c >= 0 && c < 8)
                            attacks.add(side, r, c, KING_ATTACK_VALUE);
                    }
                }
            }

            // King zone (the 3x3 block around a king), indexed by the ATTACKING
            // side. A missing king gets an off-board zone that nothing can hit.
            const int zoneRow[2] = {kingRow[1] >= 0 ? kingRow[1] : -10,
                                    kingRow[0] >= 0 ? kingRow[0] : -10};
            const int zoneCol[2] = {kingCol[1] >= 0 ? kingCol[1] : -10,
                                    kingCol[0] >= 0 ? kingCol[0] : -10};
            int attackers[2] = {};   // pieces of this side hitting the enemy king zone
            int attackUnits[2] = {}; // weighted by piece type and squares hit

            auto noteAttack = [&](int side, int type, const Reach &reach)
            {
                if (reach.zoneHits > 0)
                {
                    ++attackers[side];
                    attackUnits[side] += KING_ATTACK_WEIGHT[type] * reach.zoneHits;
                }
            };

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
                        const int advance = 6 - std::min(tableRow, 6); // 0..6

                        // Middlegame and endgame tables, blended by phase.
                        value += (PAWN_TABLE[tableRow][col] * phase +
                                  PAWN_END_TABLE[tableRow][col] * (24 - phase)) /
                                 24;

                        // Doubled pawns.
                        if (pawnsOnFile[side][col] > 1)
                            value -= 12;

                        // Isolated pawns, or failing that backward ones.
                        const bool leftEmpty = col == 0 || pawnsOnFile[side][col - 1] == 0;
                        const bool rightEmpty = col == 7 || pawnsOnFile[side][col + 1] == 0;
                        if (leftEmpty && rightEmpty)
                            value -= 15;
                        else if (isBackwardPawn(board, row, col, white))
                            value -= BACKWARD_PAWN_PENALTY;

                        // Pawn chains (protected) and side-by-side pawns (phalanx).
                        const int own = white ? 1 : -1;
                        const int behind = white ? 1 : -1; // row step toward own back rank
                        bool isProtected = false;
                        bool inPhalanx = false;
                        for (int dc = -1; dc <= 1; dc += 2)
                        {
                            const int c = col + dc;
                            if (c < 0 || c > 7)
                                continue;
                            if (board.squares[row + behind][c] == own)
                                isProtected = true;
                            if (board.squares[row][c] == own)
                                inPhalanx = true;
                        }
                        if (isProtected)
                            value += 4 + 2 * advance;
                        if (inPhalanx)
                            value += 3 + advance;

                        // Passed pawns matter more as pieces come off.
                        if (isPassedPawn(board, row, col, white))
                        {
                            const int bonus = PASSED_BONUS[advance];
                            value += bonus + bonus * (24 - phase) / 24;

                            if (isProtected)
                                value += bonus / 4;

                            // A rook behind a passed pawn, friendly or enemy.
                            value += rookBehind(board, row, col, white) *
                                     (5 + 15 * (24 - phase) / 24);
                        }
                        break;
                    }
                    case 2:
                    {
                        value += ROOK_TABLE[tableRow][col];

                        // Rooks like open and half-open files.
                        if (pawnsOnFile[side][col] == 0)
                            value += pawnsOnFile[1 - side][col] == 0 ? 25 : 12;

                        // Rook on the 7th rank, better with the king boxed in.
                        if (tableRow == 1)
                        {
                            value += ROOK_7TH_BONUS;
                            if (kingRow[1 - side] == (white ? 0 : 7))
                                value += ROOK_7TH_KING_BONUS;
                        }

                        Reach reach;
                        scanRays(board, row, col, white, STRAIGHTS,
                                 zoneRow[side], zoneCol[side], reach,
                                 attacks, side, PIECE_VALUES[type]);
                        value += ROOK_MOB_WEIGHT * (reach.squares - ROOK_MOB_BASE);
                        noteAttack(side, type, reach);
                        break;
                    }
                    case 3:
                    {
                        // Centralisation matters less once pieces come off.
                        value += KNIGHT_TABLE[tableRow][col] * (phase + 24) / 48;

                        if (isOutpost(board, row, col, white))
                            value += KNIGHT_OUTPOST_BONUS;

                        Reach reach;
                        scanKnight(board, row, col, white,
                                   zoneRow[side], zoneCol[side], reach,
                                   attacks, side, PIECE_VALUES[type]);
                        value += KNIGHT_MOB_WEIGHT * (reach.squares - KNIGHT_MOB_BASE);
                        noteAttack(side, type, reach);
                        break;
                    }
                    case 4:
                    {
                        value += BISHOP_TABLE[tableRow][col];

                        // Bad bishop: own pawns fixed on the bishop's colour.
                        value -= BAD_BISHOP_WEIGHT * (pawnsOnColor[side][(row + col) & 1] - 4);

                        Reach reach;
                        scanRays(board, row, col, white, DIAGONALS,
                                 zoneRow[side], zoneCol[side], reach,
                                 attacks, side, PIECE_VALUES[type]);
                        value += BISHOP_MOB_WEIGHT * (reach.squares - BISHOP_MOB_BASE);
                        noteAttack(side, type, reach);
                        break;
                    }
                    case 5:
                    {
                        value += QUEEN_TABLE[tableRow][col];

                        Reach reach;
                        scanRays(board, row, col, white, STRAIGHTS,
                                 zoneRow[side], zoneCol[side], reach,
                                 attacks, side, PIECE_VALUES[type]);
                        scanRays(board, row, col, white, DIAGONALS,
                                 zoneRow[side], zoneCol[side], reach,
                                 attacks, side, PIECE_VALUES[type]);
                        value += QUEEN_MOB_WEIGHT * (reach.squares - QUEEN_MOB_BASE);
                        noteAttack(side, type, reach);
                        break;
                    }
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

            // King safety beyond the shield: open files beside the king, and
            // several enemy pieces bearing down on the squares around it. A single
            // attacker is not counted as a threat. Fades out toward the endgame.
            for (int side = 0; side < 2; ++side)
            {
                if (kingRow[side] < 0)
                    continue;

                int danger = 0;

                for (int c = std::max(0, kingCol[side] - 1); c <= std::min(7, kingCol[side] + 1); ++c)
                {
                    if (pawnsOnFile[side][c] == 0)
                        danger += pawnsOnFile[1 - side][c] == 0 ? OPEN_FILE_NEAR_KING
                                                                : HALF_OPEN_NEAR_KING;
                }

                const int enemy = 1 - side;
                if (attackers[enemy] >= 2)
                    danger += std::min(attackUnits[enemy] * (attackers[enemy] - 1) * KING_ATTACK_SCALE,
                                       KING_ATTACK_CAP);

                danger = danger * phase / 24;
                score += side == 0 ? -danger : danger;
            }

            // Endgame mop-up: when one side is far ahead and the other has at most
            // a minor piece and no pawns, drive the bare king to the edge and walk
            // the winning king up to it. Without this, K+Q v K and K+R v K look
            // identical at every depth the search can see.
            for (int winner = 0; winner < 2; ++winner)
            {
                const int loser = 1 - winner;

                if (kingRow[winner] < 0 || kingRow[loser] < 0)
                    continue;
                if (pawnCount[loser] != 0 || material[loser] > MOPUP_MAX_LOSER ||
                    material[winner] - material[loser] < MOPUP_MIN_LEAD)
                    continue;

                const int lr = kingRow[loser];
                const int lc = kingCol[loser];
                const int centreDist = std::max(3 - lr, lr - 4) + std::max(3 - lc, lc - 4);
                const int kingDist = std::abs(kingRow[winner] - lr) + std::abs(kingCol[winner] - lc);
                const int bonus = MOPUP_EDGE_WEIGHT * centreDist +
                                  MOPUP_CLOSE_WEIGHT * (14 - kingDist);

                score += winner == 0 ? bonus : -bonus;
            }

            // Connected rooks.
            for (int side = 0; side < 2; ++side)
            {
                if (counts[side][2] == 2 &&
                    rooksConnected(board, rookRow[side][0], rookCol[side][0],
                                   rookRow[side][1], rookCol[side][1]))
                {
                    score += side == 0 ? CONNECTED_ROOKS_BONUS : -CONNECTED_ROOKS_BONUS;
                }
            }

            // Threats: undefended pieces, and pieces attacked by a cheaper one.
            // The side to move can save one piece, so only the threats beyond its
            // worst one count (the other side's are settled by quiescence search).
            {
                int threatTotal[2] = {};
                int threatMax[2] = {};

                for (int r = 0; r < 8; ++r)
                {
                    for (int c = 0; c < 8; ++c)
                    {
                        const int piece = board.squares[r][c];
                        const int type = std::abs(piece);
                        if (type == 0 || type == 6)
                            continue;

                        const int side = piece > 0 ? 0 : 1;
                        const int enemy = 1 - side;
                        if (attacks.count[enemy][r][c] == 0)
                            continue;

                        const int v = PIECE_VALUES[type];
                        int threat = 0;
                        if (attacks.count[side][r][c] == 0)
                            threat = v / 8; // hanging
                        else if (attacks.cheapest[enemy][r][c] < v)
                            threat = (v - attacks.cheapest[enemy][r][c]) / 8;

                        if (threat > 0)
                        {
                            threatTotal[side] += threat;
                            threatMax[side] = std::max(threatMax[side], threat);
                        }
                    }
                }

                const int mover = whiteTurn ? 0 : 1;
                const int unsavable = threatTotal[mover] - threatMax[mover];
                score += mover == 0 ? -unsavable : unsavable;
            }

            // Drawish endings: a material edge that cannot be converted.
            // scale is out of 64 (64 = keep the whole score).
            {
                int scale = 64;
                const int winner = score > 0 ? 0 : 1;
                const int loser = 1 - winner;
                const int lead = material[winner] - material[loser];

                const bool noHeavyOrKnights =
                    counts[0][2] + counts[1][2] + counts[0][5] + counts[1][5] +
                        counts[0][3] + counts[1][3] ==
                    0;
                const bool onlyRooks =
                    counts[0][2] == 1 && counts[1][2] == 1 &&
                    counts[0][3] + counts[1][3] + counts[0][4] + counts[1][4] +
                            counts[0][5] + counts[1][5] ==
                        0;

                if (counts[0][4] == 1 && counts[1][4] == 1 && noHeavyOrKnights &&
                    bishopColor[0] != bishopColor[1])
                    scale = 32; // opposite-coloured bishops
                else if (onlyRooks && std::abs(pawnCount[0] - pawnCount[1]) <= 1)
                    scale = 48; // rook ending, at most a pawn up
                else if (phase <= 8 && pawnCount[winner] == 0 && lead < MOPUP_MIN_LEAD)
                    scale = 8; // no pawns left to promote and no real material lead

                // Two knights cannot force mate against a bare king.
                if (pawnCount[0] + pawnCount[1] == 0 && material[loser] == 0 &&
                    counts[winner][3] == 2 && counts[winner][2] + counts[winner][4] + counts[winner][5] == 0)
                    scale = 0;

                score = score * scale / 64;
            }

            // Tempo: the side to move has the initiative.
            score += whiteTurn ? TEMPO_BONUS : -TEMPO_BONUS;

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

        // Remember a quiet move that caused an alpha-beta cutoff. Killer moves
        // are stored per ply; the history score rewards moves that cut off often
        // and early enough to help order them in later searches.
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

        // ---------------------------------------------------------------
        // Static exchange evaluation (SEE)
        // ---------------------------------------------------------------
        // Piece values for exchanges. The king is huge so it is never "traded".
        constexpr int SEE_VALUES[7] = {0, 100, 500, 320, 330, 900, 20000};

        // Find the least valuable piece of one side attacking square (tr, tc).
        // Works on a local copy of the board so pieces can be removed as they
        // capture, which also reveals x-ray attackers behind them.
        bool findLeastValuableAttacker(const int sq[8][8], int tr, int tc, bool white,
                                       int &outRow, int &outCol, int &outType)
        {
            const int sign = white ? 1 : -1;

            // Pawns. White pawns attack toward row 0, black pawns toward row 7.
            const int pawnRow = tr + (white ? 1 : -1);
            if (pawnRow >= 0 && pawnRow < 8)
            {
                for (int dc = -1; dc <= 1; dc += 2)
                {
                    const int c = tc + dc;
                    if (c >= 0 && c < 8 && sq[pawnRow][c] == sign)
                    {
                        outRow = pawnRow;
                        outCol = c;
                        outType = 1;
                        return true;
                    }
                }
            }

            // Knights.
            static const int KNIGHT_STEPS[8][2] = {
                {-2, -1}, {-2, 1}, {-1, -2}, {-1, 2}, {1, -2}, {1, 2}, {2, -1}, {2, 1}};
            for (const auto &step : KNIGHT_STEPS)
            {
                const int r = tr + step[0];
                const int c = tc + step[1];
                if (r >= 0 && r < 8 && c >= 0 && c < 8 && sq[r][c] == sign * 3)
                {
                    outRow = r;
                    outCol = c;
                    outType = 3;
                    return true;
                }
            }

            // First piece met when walking from the target square along a direction.
            auto scanRay = [&](int dr, int dc, int &pr, int &pc)
            {
                int r = tr + dr;
                int c = tc + dc;
                while (r >= 0 && r < 8 && c >= 0 && c < 8)
                {
                    if (sq[r][c] != 0)
                    {
                        pr = r;
                        pc = c;
                        return sq[r][c];
                    }
                    r += dr;
                    c += dc;
                }
                return 0;
            };

            static const int DIAGONALS[4][2] = {{-1, -1}, {-1, 1}, {1, -1}, {1, 1}};
            static const int STRAIGHTS[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};

            // Look for a slider of the given type along the given directions.
            auto findSlider = [&](int type, const int dirs[4][2])
            {
                for (int i = 0; i < 4; ++i)
                {
                    int pr = 0, pc = 0;
                    if (scanRay(dirs[i][0], dirs[i][1], pr, pc) == sign * type)
                    {
                        outRow = pr;
                        outCol = pc;
                        outType = type;
                        return true;
                    }
                }
                return false;
            };

            if (findSlider(4, DIAGONALS)) // Bishop
                return true;
            if (findSlider(2, STRAIGHTS)) // Rook
                return true;
            if (findSlider(5, DIAGONALS) || findSlider(5, STRAIGHTS)) // Queen
                return true;

            // King.
            for (int dr = -1; dr <= 1; ++dr)
            {
                for (int dc = -1; dc <= 1; ++dc)
                {
                    if (dr == 0 && dc == 0)
                        continue;
                    const int r = tr + dr;
                    const int c = tc + dc;
                    if (r >= 0 && r < 8 && c >= 0 && c < 8 && sq[r][c] == sign * 6)
                    {
                        outRow = r;
                        outCol = c;
                        outType = 6;
                        return true;
                    }
                }
            }

            return false;
        }

        // Net material result (centipawns) for the side making this capture,
        // assuming both sides keep recapturing on the square with their cheapest
        // piece and may stop whenever continuing would lose material.
        // Pins are ignored, which is fine for pruning.
        int staticExchange(const Board &board, const Board::Move &move)
        {
            int sq[8][8];
            for (int r = 0; r < 8; ++r)
                for (int c = 0; c < 8; ++c)
                    sq[r][c] = board.squares[r][c];

            const int fromCol = move.from[0] - 'a';
            const int fromRow = '8' - move.from[1];
            const int toCol = move.to[0] - 'a';
            const int toRow = '8' - move.to[1];

            const int mover = sq[fromRow][fromCol];
            const bool white = mover > 0;
            const int victim = std::abs(sq[toRow][toCol]);
            const bool enPassant = std::abs(mover) == 1 && fromCol != toCol && victim == 0;

            int gain[32];
            gain[0] = enPassant ? SEE_VALUES[1] : SEE_VALUES[victim];

            if (enPassant)
                sq[fromRow][toCol] = 0;
            sq[fromRow][fromCol] = 0;
            sq[toRow][toCol] = mover;

            int onSquare = SEE_VALUES[std::abs(mover)];
            bool side = !white;
            int last = 0;

            while (last < 30)
            {
                int r = 0, c = 0, type = 0;
                if (!findLeastValuableAttacker(sq, toRow, toCol, side, r, c, type))
                    break;

                ++last;
                gain[last] = onSquare - gain[last - 1];

                onSquare = SEE_VALUES[type];
                sq[r][c] = 0;
                sq[toRow][toCol] = side ? type : -type;
                side = !side;
            }

            // Either side may stop capturing if continuing would lose material.
            for (int i = last; i >= 1; --i)
                gain[i - 1] = -std::max(-gain[i - 1], gain[i]);

            return gain[0];
        }

        // Number of knights, bishops, rooks and queens on the board (both sides).
        int countPieces(const Board &board)
        {
            int count = 0;
            for (int row = 0; row < 8; ++row)
            {
                for (int col = 0; col < 8; ++col)
                {
                    const int type = std::abs(board.squares[row][col]);
                    if (type >= 2 && type <= 5)
                        ++count;
                }
            }
            return count;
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
            // A capture is skipped if it cannot raise the score to alpha/beta
            // even after winning the piece plus this safety margin.
            constexpr int DELTA_MARGIN = 200;
            // Below this many minor/major pieces, material swings are less
            // predictable (passed pawns, zugzwang), so delta pruning is off.
            constexpr int DELTA_MIN_PIECES = 5;

            if (board.isInsufficientMaterial())
                return 0;

            const bool inCheck = board.isKingChecked(whiteTurn);

            int standPat = 0;
            int bestScore;

            if (!inCheck)
            {
                // Stand-pat: assume neither side makes another capture.
                // Checked before generating moves, so many nodes stop right here.
                standPat = evaluateBoard(board, whiteTurn);
                bestScore = standPat;

                if (qply >= MAX_Q_PLY)
                    return standPat;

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

            std::vector<Board::Move> legalMoves =
                board.getLegalMoves(whiteTurn);

            // No legal moves: checkmate or stalemate.
            if (legalMoves.empty())
            {
                if (inCheck)
                    return whiteTurn ? -MATE_SCORE + ply
                                     : MATE_SCORE - ply;

                return 0;
            }

            // Emergency limit to prevent very long tactical sequences.
            if (qply >= MAX_Q_PLY)
                return evaluateBoard(board, whiteTurn);

            // Outside check only captures and promotions are searched, so keep
            // just those. Sorting the quiet moves too would be wasted work.
            std::vector<Board::Move> moves;
            if (inCheck)
            {
                moves = std::move(legalMoves);
            }
            else
            {
                moves.reserve(legalMoves.size());
                for (const Board::Move &move : legalMoves)
                {
                    if (isCaptureMove(board, move, whiteTurn) ||
                        isPromotionMove(board, move))
                        moves.push_back(move);
                }
            }

            orderMoves(board, moves, whiteTurn, ply);

            int pieceCount = -1; // Counted lazily, only if delta pruning is needed.

            for (const Board::Move &move : moves)
            {
                if (!inCheck && !isPromotionMove(board, move))
                {
                    const int fromCol = move.from[0] - 'a';
                    const int fromRow = '8' - move.from[1];
                    const int toCol = move.to[0] - 'a';
                    const int toRow = '8' - move.to[1];

                    int victim = std::abs(board.squares[toRow][toCol]);
                    if (victim == 0 && std::abs(board.squares[fromRow][fromCol]) == 1)
                        victim = 1; // En passant captures a pawn.

                    // Delta pruning: even winning the piece cannot help.
                    if (pieceCount < 0)
                        pieceCount = countPieces(board);

                    if (pieceCount >= DELTA_MIN_PIECES)
                    {
                        const int optimistic = PIECE_VALUES[victim] + DELTA_MARGIN;
                        if (whiteTurn && standPat + optimistic <= alpha)
                            continue;
                        if (!whiteTurn && standPat - optimistic >= beta)
                            continue;
                    }

                    // Skip captures that lose material in the exchange on that square.
                    if (staticExchange(board, move) < 0)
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

        // Score of a repetition draw, from White's perspective.
        int repetitionDrawScore()
        {
            return searchingAsWhite ? -REPEAT_CONTEMPT : REPEAT_CONTEMPT;
        }

        // A position is a draw if it already occurs on the current search line
        // (twofold: the same side can force it again), or if it has already
        // happened twice in the real game (this would be the third time).
        bool isRepetitionDraw(const std::string &key)
        {
            if (std::find(searchPath.begin(), searchPath.end(), key) != searchPath.end())
                return true;

            const auto seen = seenPositions.find(key);
            return seen != seenPositions.end() && seen->second >= 2;
        }

        // Keeps searchPath in step with the recursion, on every way out.
        struct PathGuard
        {
            explicit PathGuard(const std::string &key) { searchPath.push_back(key); }
            ~PathGuard() { searchPath.pop_back(); }
            PathGuard(const PathGuard &) = delete;
            PathGuard &operator=(const PathGuard &) = delete;
        };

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

            // Repetition: a repeated position needs no further search.
            const std::string key = board.positionKey(whiteTurn);
            if (isRepetitionDraw(key))
                return repetitionDrawScore();

            const bool inCheck = board.isKingChecked(whiteTurn);

            // Horizon node: go straight to quiescence search instead of generating
            // the legal moves here and again inside it. With very few pieces left
            // the exact path below is kept, so stalemates at the horizon are
            // still detected.
            if (depth == 0 && (!inCheck || checkExtensionsLeft <= 0) &&
                countPieces(board) >= 4)
            {
                return quiescenceSearch(board, whiteTurn, alpha, beta, ply, 0);
            }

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

            // This position is now an ancestor of everything searched below it.
            PathGuard pathGuard(key);

            int nextDepth = depth - 1;
            int nextExtensions = checkExtensionsLeft;

            // Extend the search by one ply to find a legal check evasion.
            if (depth == 0 && inCheck)
            {
                nextDepth = 0;
                nextExtensions--;
            }

            // Late move reduction: quiet moves late in the ordered list are rarely
            // best, so they are first searched one ply shallower. If such a move
            // still looks better than the current best it is searched again at
            // full depth, so a good move is not lost. Captures, promotions, killer
            // moves, checks and moves made while in check are never reduced.
            auto isKiller = [&](const Board::Move &move)
            {
                const int from = squareIndex(move.from);
                const int to = squareIndex(move.to);
                const int p = std::min(ply, MAX_HEURISTIC_PLY - 1);
                return (killerMoves[p][0].from == from && killerMoves[p][0].to == to) ||
                       (killerMoves[p][1].from == from && killerMoves[p][1].to == to);
            };
            auto reductionFor = [&](const Board::Move &move, size_t moveIndex,
                                    const Board &after)
            {
                if (depth < 3 || moveIndex < 4 || inCheck)
                    return 0;
                if (isCaptureMove(board, move, whiteTurn) ||
                    isPromotionMove(board, move) || isKiller(move))
                    return 0;
                if (after.isKingChecked(!whiteTurn))
                    return 0;
                return 1;
            };

            if (whiteTurn)
            {
                int bestScore = std::numeric_limits<int>::min();
                Board::Move bestMove;
                bool hasBestMove = false;

                for (size_t moveIndex = 0; moveIndex < legalMoves.size(); ++moveIndex)
                {
                    const Board::Move &move = legalMoves[moveIndex];
                    Board nextBoard = board;

                    if (!nextBoard.movePiece(
                            move.from, move.to, true, move.promotionType))
                        continue;

                    const int reduce = reductionFor(move, moveIndex, nextBoard);
                    int score = minimax(
                        nextBoard,
                        nextDepth - reduce,
                        false,
                        alpha,
                        beta,
                        ply + 1,
                        nextExtensions);

                    // The reduced search found something good: verify at full depth.
                    if (reduce > 0 && score > alpha)
                    {
                        score = minimax(
                            nextBoard,
                            nextDepth,
                            false,
                            alpha,
                            beta,
                            ply + 1,
                            nextExtensions);
                    }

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

                for (size_t moveIndex = 0; moveIndex < legalMoves.size(); ++moveIndex)
                {
                    const Board::Move &move = legalMoves[moveIndex];
                    Board nextBoard = board;

                    if (!nextBoard.movePiece(
                            move.from, move.to, false, move.promotionType))
                        continue;

                    const int reduce = reductionFor(move, moveIndex, nextBoard);
                    int score = minimax(
                        nextBoard,
                        nextDepth - reduce,
                        true,
                        alpha,
                        beta,
                        ply + 1,
                        nextExtensions);

                    // The reduced search found something good: verify at full depth.
                    if (reduce > 0 && score < beta)
                    {
                        score = minimax(
                            nextBoard,
                            nextDepth,
                            true,
                            alpha,
                            beta,
                            ply + 1,
                            nextExtensions);
                    }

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
            const std::string rootKey = board.positionKey(whiteSide);

            // Does this call continue the game we were already playing? It does if
            // the position is the one we left, or one legal opponent move after it.
            // Anything else (including the start position) is a new game.
            bool continuing = false;
            if (haveLastBoard && rootKey != Board().positionKey(true))
            {
                if (rootKey == lastKeyAfterBotMove)
                {
                    continuing = true;
                }
                else
                {
                    for (const Board::Move &reply :
                         lastBoardAfterBotMove.getLegalMoves(!whiteSide))
                    {
                        Board next = lastBoardAfterBotMove;
                        if (next.movePiece(reply.from, reply.to, !whiteSide,
                                           reply.promotionType) &&
                            next.positionKey(whiteSide) == rootKey)
                        {
                            continuing = true;
                            break;
                        }
                    }
                }
            }

            if (!continuing)
                seenPositions.clear(); // new game
            ++seenPositions[rootKey];

            // Count the position after our move too, and remember it for the next call.
            auto recordBotMove = [&](const std::string &from, const std::string &to)
            {
                Board after = board;
                if (!after.movePiece(from, to, whiteSide, 5))
                    return;

                lastKeyAfterBotMove = after.positionKey(!whiteSide);
                lastBoardAfterBotMove = after;
                haveLastBoard = true;
                ++seenPositions[lastKeyAfterBotMove];
            };

            static const auto book = buildBook();
            static std::mt19937 rng(std::random_device{}());

            const auto entry = book.find(board.positionKey(whiteSide));
            if (entry != book.end())
            {
                std::uniform_int_distribution<size_t> pick(0, entry->second.size() - 1);
                const std::string move = entry->second[pick(rng)];
                moveFrom = move.substr(0, 2);
                moveTo = move.substr(2, 2);
                recordBotMove(moveFrom, moveTo);
                return true;
            }

            // Iterative deepening: search depth 1, 2, ... up to searchDepth. The
            // shallow passes are cheap and fill the transposition table, and the
            // best move of each pass is tried first in the next, so the deepest
            // pass prunes far more than a single direct search would.
            searchingAsWhite = whiteSide;
            std::vector<Board::Move> rootMoves = candidates;

            for (int depth = 1; depth <= searchDepth; ++depth)
            {
                searchPath.clear();
                searchPath.push_back(rootKey);

                foundMove = false;
                bestScore = whiteSide
                                ? std::numeric_limits<int>::min()
                                : std::numeric_limits<int>::max();
                size_t bestIndex = 0;

                for (size_t i = 0; i < rootMoves.size(); ++i)
                {
                    const Board::Move &move = rootMoves[i];

                    // Simulate the candidate move on a board copy.
                    Board nextBoard = board;

                    if (!nextBoard.movePiece(
                            move.from,
                            move.to,
                            whiteSide,
                            move.promotionType))
                        continue;

                    // Small nudge against returning to a position already seen.
                    const auto seen = seenPositions.find(nextBoard.positionKey(!whiteSide));
                    const int penalty =
                        REPEAT_TIEBREAK * (seen == seenPositions.end() ? 0 : seen->second);

                    // Only a move that beats the best so far matters, so search with
                    // that as the window (shifted by the penalty added below).
                    int alpha = std::numeric_limits<int>::min();
                    int beta = std::numeric_limits<int>::max();
                    if (foundMove)
                    {
                        if (whiteSide)
                            alpha = bestScore + penalty;
                        else
                            beta = bestScore - penalty;
                    }

                    int score = minimax(
                        nextBoard,
                        depth - 1,
                        !whiteSide,
                        alpha,
                        beta,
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
                        bestIndex = i;
                        foundMove = true;
                    }
                }

                if (!foundMove)
                    break;

                // Try the best move first on the next pass.
                std::rotate(rootMoves.begin(),
                            rootMoves.begin() + bestIndex,
                            rootMoves.begin() + bestIndex + 1);

                // A forced win has been found; searching deeper cannot improve it.
                if (whiteSide ? bestScore > MATE_SCORE - 1000
                              : bestScore < -MATE_SCORE + 1000)
                    break;
            }

            if (foundMove)
            {
                moveFrom = rootMoves.front().from;
                moveTo = rootMoves.front().to;
            }
            if (foundMove)
                recordBotMove(moveFrom, moveTo);

            return foundMove;
        }
