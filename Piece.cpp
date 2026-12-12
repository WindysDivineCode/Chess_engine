#include "Piece.h"
#include "Board.h"
#include <cstdlib>
#include <string>


namespace {
// Sliding pieces (rooks, bishops, and queens) cannot pass through other pieces.
// This helper checks only squares between the source and destination; the
// destination itself may hold an opponent piece. Board::movePiece checks that
// the destination is not occupied by a friendly piece.
bool pathIsClear(int fromX, int fromY, int toX, int toY, const Board& board) {
    // Each step is -1, 0, or 1, indicating the direction along each axis.
    const int stepX = (toX > fromX) - (toX < fromX);
    const int stepY = (toY > fromY) - (toY < fromY);
    int x = fromX + stepX;
    int y = fromY + stepY;

    // Walk from the square next to the piece up to (but not including) the target.
    while (x != toX || y != toY) {
        if (board.squares[y][x] != 0) return false; // Any occupied intermediate square blocks the path.
        x += stepX;
        y += stepY;
    }
    return true;
}
}
namespace {
    std::string lastMovedPiece;
}


std::string getPieceName(int piece) {
    if (piece == 0 || std::abs(piece) > 6)
        return "Unknown";

    const std::string names[] = {"Pawn", "Rook", "Knight", "Bishop", "Queen", "King"};
    return names[std::abs(piece) - 1];
}



bool Pawn::canMoveTo(int x, int y, const Board& board) const {
    // dx and dy describe the destination relative to the pawn's current square.
    const int dx = x - getX();
    const int dy = y - getY();
    // White advances toward smaller row indices; black advances toward larger ones.
    const int direction = isWhite() ? -1 : 1;
    // The initial row allows a pawn's first move to cover two squares.
    const int startRow = isWhite() ? 6 : 1;
    const int destination = board.squares[y][x];

    // A pawn moves straight ahead by one square only if that square is empty.
    if (dx == 0 && destination == 0) {
        if (dy == direction) return true;

        // From its initial row, a pawn may advance two squares if the square
        // directly ahead is empty too. The destination was already checked above.
        if (getY() == startRow && dy == 2 * direction &&
            board.squares[getY() + direction][getX()] == 0) return true;
    }
    
    // Pawns capture one square diagonally forward, and only capture an enemy.
    // En passant and promotion require additional game-state handling.
    return std::abs(dx) == 1 && dy == direction &&
           destination != 0 && (destination > 0) != isWhite();
}

bool Rook::canMoveTo(int x, int y, const Board& board) const {
    // A rook changes only its file (column) or rank (row), not both.
    if (x != getX() && y != getY()) return false;
    // The shared path check prevents the rook from jumping over pieces.
    return pathIsClear(getX(), getY(), x, y, board);
}

bool Knight::canMoveTo(int x, int y, const Board&) const {
    // A knight moves in an L: two squares on one axis and one on the other.
    // Unlike sliding pieces, it can jump over pieces, so the board is not needed.
    const int dx = std::abs(x - getX());
    const int dy = std::abs(y - getY());
    return (dx == 1 && dy == 2) || (dx == 2 && dy == 1);
}

bool Bishop::canMoveTo(int x, int y, const Board& board) const {
    // A bishop's diagonal move has equal row and column distance.
    if (std::abs(x - getX()) != std::abs(y - getY())) return false;
    // The diagonal is allowed only if no piece blocks the way.
    return pathIsClear(getX(), getY(), x, y, board);
}

bool Queen::canMoveTo(int x, int y, const Board& board) const {
    // A queen can move like either a rook (same row/column) or a bishop (diagonal).
    const int dx = std::abs(x - getX());
    const int dy = std::abs(y - getY());
    if (x != getX() && y != getY() && dx != dy) return false;
    // Rook-like and bishop-like moves both need an unobstructed path.
    return pathIsClear(getX(), getY(), x, y, board);
}

bool King::canMoveTo(int x, int y, const Board&) const {
    // The king may move one square along either axis, including diagonally,
    // but must actually change squares. Check safety and castling are separate rules.
    const int dx = std::abs(x - getX());
    const int dy = std::abs(y - getY());
    return dx <= 1 && dy <= 1 && (dx != 0 || dy != 0);
}
