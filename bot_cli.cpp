// bot_cli.cpp -- run MinimaxBot once from the command line.
//
//   bot_cli "<fen>"            [moves...] [--depth N]
//   bot_cli startpos           [moves...] [--depth N]
//
// Prints one move in UCI notation (e2e4, e7e8q) and exits.
//
// Both forms are exact: a FEN sets piece placement, side to move, castling
// rights and the en passant square (via Board::loadFen), and `startpos` plus
// the moves played so far replays the game through Board::movePiece.

#include "Bot.h"
#include "Board.h"
#include <cctype>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    // Play a UCI move by finding it among the legal moves, so we never have to
    // guess how Board encodes "no promotion".
    bool applyUciMove(Board &board, bool &whiteToMove, const std::string &uci)
    {
        if (uci.size() < 4)
            return false;

        const std::string from = uci.substr(0, 2);
        const std::string to = uci.substr(2, 2);

        int promotion = 0;
        if (uci.size() >= 5)
        {
            switch (std::tolower(static_cast<unsigned char>(uci[4])))
            {
            case 'q': promotion = 5; break;
            case 'r': promotion = 2; break;
            case 'b': promotion = 4; break;
            case 'n': promotion = 3; break;
            default: return false;
            }
        }

        for (const Board::Move &m : board.getLegalMoves(whiteToMove))
        {
            if (m.fromString() != from || m.toString() != to)
                continue;
            if (promotion != 0 && m.promotionType != promotion)
                continue;
            if (!board.movePiece(m.from, m.to, whiteToMove, m.promotionType))
                return false;
            whiteToMove = !whiteToMove;
            return true;
        }
        return false;
    }
}

int main(int argc, char **argv)
{
    if (argc < 2)
    {
        std::cerr << "usage: bot_cli <fen|startpos> [uci moves...] [--depth N]\n";
        return 2;
    }

    int depth = 7;
    std::vector<std::string> moves;
    for (int i = 2; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--depth" && i + 1 < argc)
            depth = std::atoi(argv[++i]);
        else
            moves.push_back(arg);
    }

    Board board;
    bool whiteToMove = true;

    const std::string first = argv[1];
    if (first != "startpos" && !board.loadFen(first, whiteToMove))
    {
        std::cerr << "bad FEN: " << first << "\n";
        return 2;
    }

    for (const std::string &m : moves)
    {
        if (!applyUciMove(board, whiteToMove, m))
        {
            std::cerr << "illegal or unparsable move: " << m << "\n";
            return 2;
        }
    }

    MinimaxBot bot(depth);
    std::string from, to;
    if (!bot.chooseMove(board, whiteToMove, from, to))
    {
        std::cerr << "no legal move\n";
        return 1;
    }

    // chooseMove only returns the two squares, and it always promotes to a queen.
    std::string out = from + to;
    const int fromRow = 8 - (from[1] - '0');
    const int fromCol = from[0] - 'a';
    const int toRank = to[1] - '0';
    if (std::abs(board.squares[fromRow][fromCol]) == 1 && (toRank == 1 || toRank == 8))
        out += 'q';

    std::cout << out << std::endl;
    return 0;
}
