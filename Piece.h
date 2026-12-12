#ifndef PIECE_H
#define PIECE_H
#include <string>
class Board;

// Names the piece types used by the polymorphic movement rules.
enum class PieceType { Pawn, Rook, Knight, Bishop, Queen, King };

std::string getPieceName(int piece);
// Base class for a piece's movement rule.
// Coordinates use board columns for x (a=0..h=7) and rows for y (8=0..1=7).
class Piece {
public:
    Piece(PieceType type, bool isWhite, int x, int y)
        : type_(type), isWhite_(isWhite), x_(x), y_(y) {}
    virtual ~Piece() = default;

    // Returns whether this piece's movement pattern allows the destination.
    // Board::movePiece separately checks turns, friendly pieces, and board bounds.
    virtual bool canMoveTo(int x, int y, const Board& board) const = 0;

    PieceType getType() const { return type_; }
    bool isWhite() const { return isWhite_; }
    int getX() const { return x_; }
    int getY() const { return y_; }

private:
    PieceType type_;
    bool isWhite_;
    int x_;
    int y_;
};

// Pawns move toward decreasing row numbers when white and increasing row
// numbers when black. Includes a two-square first move and diagonal captures.
class Pawn : public Piece {
public:
    Pawn(bool isWhite, int x, int y) : Piece(PieceType::Pawn, isWhite, x, y) {}
    bool canMoveTo(int x, int y, const Board& board) const override;
};

// Rooks move horizontally or vertically, provided the path is clear.
class Rook : public Piece {
public:
    Rook(bool isWhite, int x, int y) : Piece(PieceType::Rook, isWhite, x, y) {}
    bool canMoveTo(int x, int y, const Board& board) const override;
};

// Knights move in a 2-by-1 L shape and can jump over other pieces.
class Knight : public Piece {
public:
    Knight(bool isWhite, int x, int y) : Piece(PieceType::Knight, isWhite, x, y) {}
    bool canMoveTo(int x, int y, const Board& board) const override;
};

// Bishops move diagonally, provided the path is clear.
class Bishop : public Piece {
public:
    Bishop(bool isWhite, int x, int y) : Piece(PieceType::Bishop, isWhite, x, y) {}
    bool canMoveTo(int x, int y, const Board& board) const override;
};

// Queens move horizontally, vertically, or diagonally, provided the path is clear.
class Queen : public Piece {
public:
    Queen(bool isWhite, int x, int y) : Piece(PieceType::Queen, isWhite, x, y) {}
    bool canMoveTo(int x, int y, const Board& board) const override;
};

// Kings move one square in any direction. Check and castling are not handled here.
class King : public Piece {
public:
    King(bool isWhite, int x, int y) : Piece(PieceType::King, isWhite, x, y) {}
    bool canMoveTo(int x, int y, const Board& board) const override;
};

#endif
