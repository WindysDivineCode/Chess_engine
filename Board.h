#ifndef BOARD_H
#define BOARD_H

#include <string>
#include <vector>
#include <cstdint>

class Board {
public:
    // A legal move stores algebraic endpoints and the chosen promotion piece.
    struct Move {
        std::uint8_t from = 64;
        std::uint8_t to = 64;
        int promotionType = 5;
        std::string fromString() const;
        std::string toString() const;
    };
    struct Undo {
        int fromRow, fromCol, toRow, toCol;
        int movedPiece, capturedPiece;
        int enPassantCapturedRow, enPassantCapturedCol;
        int previousEnPassantRow, previousEnPassantCol;
        bool whiteKingSideCastle, whiteQueenSideCastle;
        bool blackKingSideCastle, blackQueenSideCastle;
        bool castling;
        int rookFromCol, rookToCol;
        std::uint64_t previousHash;
    };
    struct NullUndo {
        int previousEnPassantRow, previousEnPassantCol;
        std::uint64_t previousHash;
    };
    // Board encoding: 0 is empty; 1 pawn, 2 rook, 3 knight, 4 bishop,
    // 5 queen, 6 king. Positive values are white; negative values are black.
    // squares[row][column], with row 0 at rank 8 and column 0 at file a.
    int squares[8][8];

    Board();

    // Attempts a move written in algebraic square form (for example, "e2" to "e4").
    // Returns false if the input, turn, destination, or piece movement is invalid.
    bool movePiece(const std::string& from, const std::string& to, bool whiteTurn,
                   int promotionType = 5);
    bool movePiece(int fromSquare, int toSquare, bool whiteTurn, int promotionType = 5);
    bool makeMove(const Move& move, bool whiteTurn, Undo& undo);
    void unmakeMove(const Undo& undo);
    void makeNullMove(NullUndo& undo);
    void unmakeNullMove(const NullUndo& undo);
    std::uint64_t positionHash(bool whiteToMove) const;

    // Returns every legal move, including each available promotion choice.
    std::vector<Move> getLegalMoves(bool whiteSide, bool capturesOnly = false) const;

    // Returns true when the selected side is in check and has no legal reply.
    bool isCheckmate(bool whiteSide) const;

    // Returns true when the selected side is not in check and has no legal move.
    bool isStalemate(bool whiteSide) const;

    // Returns true for positions covered by the insufficient-material draw rule.
    bool isInsufficientMaterial() const;

    // Builds a key from the board, side to move, castling rights, and legal en passant.
    std::string positionKey(bool whiteToMove) const;


    bool isKingChecked(bool whiteSide) const;
    
    bool loadFen(const std::string& fen, bool& whiteToMove);

private:
    void recomputeHash();
    // The destination square of the previous two-square pawn move, or -1 if
    // en passant is not currently available.
    int enPassantPawnRow_;
    int enPassantPawnCol_;
    bool whiteKingSideCastle_;
    bool whiteQueenSideCastle_;
    bool blackKingSideCastle_;
    bool blackQueenSideCastle_;
    std::uint64_t zobristHash_;
};

#endif


