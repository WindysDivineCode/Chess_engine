#include <cstdlib>
#include <iostream>
#include <memory>
#include <array>
#include <random>
#include <sstream>
#include <string>
#include "Board.h"
#include "Piece.h"

namespace
{
    struct ZobristKeys
    {
        std::uint64_t piece[13][64]{};
        std::uint64_t castling[16]{};
        std::uint64_t enPassant[8]{};
        std::uint64_t sideToMove{};
        ZobristKeys()
        {
            std::mt19937_64 rng(0x9e3779b97f4a7c15ULL);
            for (auto &bySquare : piece)
                for (auto &key : bySquare) key = rng();
            for (auto &key : castling) key = rng();
            for (auto &key : enPassant) key = rng();
            sideToMove = rng();
        }
    };
    const ZobristKeys &zobristKeys()
    {
        static const ZobristKeys keys;
        return keys;
    }
    int pieceIndex(int piece) { return piece + 6; }
    int castlingIndex(bool wk, bool wq, bool bk, bool bq)
    {
        return (wk ? 1 : 0) | (wq ? 2 : 0) | (bk ? 4 : 0) | (bq ? 8 : 0);
    }
    // Check whether any piece of the attacking side can move to the target square.
    // The target may be occupied by the king, so ordinary capture rules apply.
    bool isSquareAttacked(const Board &board, int targetCol, int targetRow,
                          bool attackerIsWhite)
    {
        const int sign = attackerIsWhite ? 1 : -1;
        // True if (col, row) is on the board and holds this attacking piece type.
        const auto has = [&](int col, int row, int type)
        {
            return col >= 0 && col < 8 && row >= 0 && row < 8 &&
                   board.squares[row][col] == sign * type;
        };

        // White pawns attack toward row 0, so they sit one row below the target.
        const int pawnRow = targetRow + sign;
        if (has(targetCol - 1, pawnRow, 1) || has(targetCol + 1, pawnRow, 1))
            return true;

        static constexpr int knightSteps[8][2] = {
            {1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
        for (const auto &step : knightSteps)
            if (has(targetCol + step[0], targetRow + step[1], 3))
                return true;

        // Check all eight directions for a king, then for a sliding piece.
        for (int dx = -1; dx <= 1; ++dx)
        {
            for (int dy = -1; dy <= 1; ++dy)
            {
                if (dx == 0 && dy == 0)
                    continue;
                if (has(targetCol + dx, targetRow + dy, 6))
                    return true;

                const int slider = (dx != 0 && dy != 0) ? 4 : 2; // bishop or rook
                int col = targetCol + dx, row = targetRow + dy;
                while (col >= 0 && col < 8 && row >= 0 && row < 8)
                {
                    if (board.squares[row][col] != 0)
                    {
                        if (has(col, row, slider) || has(col, row, 5))
                            return true;
                        break; // The first piece blocks everything behind it.
                    }
                    col += dx;
                    row += dy;
                }
            }
        }
        return false;
    }

    // Locate the requested king and test its square against every opposing piece.
    // Treat a missing king as an invalid position that is in check.
    bool isKingInCheck(const Board &board, bool kingIsWhite)
    {
        const int kingCode = kingIsWhite ? 6 : -6;
        for (int row = 0; row < 8; ++row)
        {
            for (int col = 0; col < 8; ++col)
            {
                if (board.squares[row][col] == kingCode)
                    return isSquareAttacked(board, col, row, !kingIsWhite);
            }
        }
        return true; // A missing king makes the position invalid.
    }
}

// Set up the board in the standard chess starting position.
Board::Board()
    : enPassantPawnRow_(-1), enPassantPawnCol_(-1),
      whiteKingSideCastle_(true), whiteQueenSideCastle_(true),
      blackKingSideCastle_(true), blackQueenSideCastle_(true), zobristHash_(0)
{
    // Positive numbers represent white pieces, negative numbers black pieces,
    // and zero represents an empty square. Rows are stored from rank 8 to rank 1.

    int startingPosition[8][8] = {// standard starting position

                                  {-2, -3, -4, -5, -6, -4, -3, -2},
                                  {-1, -1, -1, -1, -1, -1, -1, -1},
                                  {0, 0, 0, 0, 0, 0, 0, 0},
                                  {0, 0, 0, 0, 0, 0, 0, 0},
                                  {0, 0, 0, 0, 0, 0, 0, 0},
                                  {0, 0, 0, 0, 0, 0, 0, 0},
                                  {1, 1, 1, 1, 1, 1, 1, 1},
                                  {2, 3, 4, 5, 6, 4, 3, 2}};

    // Copy the starting layout into the board's square array.
    for (int row = 0; row < 8; ++row)
        for (int col = 0; col < 8; ++col)
            squares[row][col] = startingPosition[row][col];
    recomputeHash();
}

std::string Board::Move::fromString() const
{
    return from < 64 ? std::string{char('a' + from % 8), char('8' - from / 8)} : std::string{};
}

std::string Board::Move::toString() const
{
    return to < 64 ? std::string{char('a' + to % 8), char('8' - to / 8)} : std::string{};
}

void Board::recomputeHash()
{
    const auto &keys = zobristKeys();
    zobristHash_ = 0;
    for (int row = 0; row < 8; ++row)
        for (int col = 0; col < 8; ++col)
        {
            const int piece = squares[row][col];
            if (piece) zobristHash_ ^= keys.piece[pieceIndex(piece)][row * 8 + col];
        }
    zobristHash_ ^= keys.castling[castlingIndex(whiteKingSideCastle_, whiteQueenSideCastle_,
                                               blackKingSideCastle_, blackQueenSideCastle_)];
    if (enPassantPawnCol_ >= 0) zobristHash_ ^= keys.enPassant[enPassantPawnCol_];
}

std::uint64_t Board::positionHash(bool whiteToMove) const
{
    return zobristHash_ ^ (whiteToMove ? 0 : zobristKeys().sideToMove);
}

bool Board::makeMove(const Move &move, bool whiteTurn, Undo &undo)
{
    if (move.from >= 64 || move.to >= 64) return false;
    const int fr = move.from / 8, fc = move.from % 8;
    const int tr = move.to / 8, tc = move.to % 8;
    undo = {fr, fc, tr, tc, squares[fr][fc], squares[tr][tc], -1, -1,
            enPassantPawnRow_, enPassantPawnCol_, whiteKingSideCastle_, whiteQueenSideCastle_,
            blackKingSideCastle_, blackQueenSideCastle_, false, -1, -1, zobristHash_};
    const bool pawnEp = std::abs(undo.movedPiece) == 1 && fc != tc && undo.capturedPiece == 0;
    if (pawnEp) { undo.enPassantCapturedRow = fr; undo.enPassantCapturedCol = tc; }
    const int home = whiteTurn ? 7 : 0;
    undo.castling = std::abs(undo.movedPiece) == 6 && fr == home && fc == 4 && tr == home && std::abs(tc - fc) == 2;
    if (undo.castling) { undo.rookFromCol = tc > fc ? 7 : 0; undo.rookToCol = tc > fc ? 5 : 3; }
    if (!movePiece(move.from, move.to, whiteTurn, move.promotionType)) return false;
    return true;
}

void Board::unmakeMove(const Undo &undo)
{
    squares[undo.fromRow][undo.fromCol] = undo.movedPiece;
    squares[undo.toRow][undo.toCol] = undo.capturedPiece;
    if (undo.enPassantCapturedRow >= 0)
        squares[undo.enPassantCapturedRow][undo.enPassantCapturedCol] = -undo.movedPiece;
    if (undo.castling)
    {
        const int row = undo.fromRow;
        squares[row][undo.rookFromCol] = squares[row][undo.rookToCol];
        squares[row][undo.rookToCol] = 0;
    }
    enPassantPawnRow_ = undo.previousEnPassantRow;
    enPassantPawnCol_ = undo.previousEnPassantCol;
    whiteKingSideCastle_ = undo.whiteKingSideCastle;
    whiteQueenSideCastle_ = undo.whiteQueenSideCastle;
    blackKingSideCastle_ = undo.blackKingSideCastle;
    blackQueenSideCastle_ = undo.blackQueenSideCastle;
    zobristHash_ = undo.previousHash;
}

void Board::makeNullMove(NullUndo &undo)
{
    undo = {enPassantPawnRow_, enPassantPawnCol_, zobristHash_};
    enPassantPawnRow_ = enPassantPawnCol_ = -1;
    recomputeHash();
}

void Board::unmakeNullMove(const NullUndo &undo)
{
    enPassantPawnRow_ = undo.previousEnPassantRow;
    enPassantPawnCol_ = undo.previousEnPassantCol;
    zobristHash_ = undo.previousHash;
}

// Try to move a piece from one algebraic square (such as "e2") to another.
// Return false if the input, turn, destination, or piece-specific movement is invalid.
bool Board::movePiece(const std::string &from, const std::string &to, bool whiteTurn,
                      int promotionType)
{
    if (from.size() != 2 || to.size() != 2)
        return false;
    const int fc = from[0] - 'a', fr = '8' - from[1];
    const int tc = to[0] - 'a', tr = '8' - to[1];
    if (fc < 0 || fc > 7 || fr < 0 || fr > 7 || tc < 0 || tc > 7 || tr < 0 || tr > 7)
        return false;
    return movePiece(fr * 8 + fc, tr * 8 + tc, whiteTurn, promotionType);
}

bool Board::movePiece(int fromSquare, int toSquare, bool whiteTurn, int promotionType)
{
    const bool oldWk = whiteKingSideCastle_, oldWq = whiteQueenSideCastle_;
    const bool oldBk = blackKingSideCastle_, oldBq = blackQueenSideCastle_;
    const int oldEpCol = enPassantPawnCol_;
    if (fromSquare < 0 || fromSquare >= 64 || toSquare < 0 || toSquare >= 64)
        return false;
    const int fromRow = fromSquare / 8, fromCol = fromSquare % 8;
    const int toRow = toSquare / 8, toCol = toSquare % 8;

    const int value = squares[fromRow][fromCol];
    const int target = squares[toRow][toCol];

    // The source must contain a piece belonging to the side whose turn it is.
    if (value == 0 || (value > 0) != whiteTurn)
        return false;

    // A piece cannot capture one of its own side's pieces or stay on its square.
    if (target != 0 && (target > 0) == whiteTurn)
        return false;
    if (fromCol == toCol && fromRow == toRow)
        return false;

    // Piece types are encoded as 1=pawn, 2=rook, 3=knight, 4=bishop,
    // 5=queen, and 6=king. Create the matching movement-rule object.
    const int type = std::abs(value);
    const bool promotes = type == 1 && toRow == (whiteTurn ? 0 : 7);
    if (promotes && (promotionType < 2 || promotionType > 5))
        return false;

    std::unique_ptr<Piece> rule;
    switch (type)
    {
    case 1:
        rule = std::make_unique<Pawn>(whiteTurn, fromCol, fromRow);
        break;
    case 2:
        rule = std::make_unique<Rook>(whiteTurn, fromCol, fromRow);
        break;
    case 3:
        rule = std::make_unique<Knight>(whiteTurn, fromCol, fromRow);
        break;
    case 4:
        rule = std::make_unique<Bishop>(whiteTurn, fromCol, fromRow);
        break;
    case 5:
        rule = std::make_unique<Queen>(whiteTurn, fromCol, fromRow);
        break;
    case 6:
        rule = std::make_unique<King>(whiteTurn, fromCol, fromRow);
        break;
    default:
        return false; // The board contains an unknown piece code.
    }

    const int homeRow = whiteTurn ? 7 : 0;
    const bool kingSideCastle = type == 6 && fromRow == homeRow && fromCol == 4 &&
                                toRow == homeRow && toCol == 6;
    const bool queenSideCastle = type == 6 && fromRow == homeRow && fromCol == 4 &&
                                 toRow == homeRow && toCol == 2;
    const bool castling = kingSideCastle || queenSideCastle;

    if (castling)
    {
        const bool rightAvailable = whiteTurn
                                        ? (kingSideCastle ? whiteKingSideCastle_ : whiteQueenSideCastle_)
                                        : (kingSideCastle ? blackKingSideCastle_ : blackQueenSideCastle_);
        const int rookCol = kingSideCastle ? 7 : 0;
        const int rookCode = whiteTurn ? 2 : -2;
        if (!rightAvailable || squares[homeRow][rookCol] != rookCode)
            return false;

        // Every square between the king and rook must be empty.
        const int firstEmptyCol = kingSideCastle ? 5 : 1;
        const int lastEmptyCol = kingSideCastle ? 6 : 3;
        for (int col = firstEmptyCol; col <= lastEmptyCol; ++col)
            if (squares[homeRow][col] != 0)
                return false;

        // The king cannot castle out of check or through an attacked square.
        if (isKingInCheck(*this, whiteTurn))
            return false;
        const int transitCol = kingSideCastle ? 5 : 3;
        squares[homeRow][4] = 0;
        squares[homeRow][transitCol] = value;
        const bool transitAttacked = isKingInCheck(*this, whiteTurn);
        squares[homeRow][4] = value;
        squares[homeRow][transitCol] = 0;
        if (transitAttacked)
            return false;
    }

    // En passant is available only immediately after an opposing pawn moves
    // two squares. The capturing pawn moves diagonally into the empty square
    // behind that pawn.
    const int direction = whiteTurn ? -1 : 1;
    const bool enPassant = type == 1 && target == 0 &&
                           enPassantPawnRow_ == fromRow &&
                           enPassantPawnCol_ == toCol &&
                           toRow == enPassantPawnRow_ + direction &&
                           std::abs(toCol - fromCol) == 1 &&
                           squares[enPassantPawnRow_][enPassantPawnCol_] == (whiteTurn ? -1 : 1);

    // Let the piece's rule check ordinary moves; en passant is checked above
    // because it captures a pawn that is not on the destination square.
    if (!castling && !enPassant && !rule->canMoveTo(toCol, toRow, *this))
        return false;

    // Apply the move temporarily so we can check the resulting position.
    squares[toRow][toCol] = value;
    squares[fromRow][fromCol] = 0;
    if (enPassant)
        squares[fromRow][toCol] = 0;
    if (promotes)
        squares[toRow][toCol] = whiteTurn ? promotionType : -promotionType;
    if (castling)
    {
        const int rookFromCol = kingSideCastle ? 7 : 0;
        const int rookToCol = kingSideCastle ? 5 : 3;
        squares[homeRow][rookToCol] = squares[homeRow][rookFromCol];
        squares[homeRow][rookFromCol] = 0;
    }

    // Reject and undo moves that leave the moving side's king in check.
    if (isKingInCheck(*this, whiteTurn))
    {
        squares[fromRow][fromCol] = value;
        squares[toRow][toCol] = target;
        if (enPassant)
            squares[fromRow][toCol] = -value;
        if (castling)
        {
            const int rookFromCol = kingSideCastle ? 7 : 0;
            const int rookToCol = kingSideCastle ? 5 : 3;
            squares[homeRow][rookFromCol] = squares[homeRow][rookToCol];
            squares[homeRow][rookToCol] = 0;
        }
        return false;
    }

    // Moving a king or rook, or capturing a rook on its original corner,
    // permanently removes the corresponding castling right.
    if (type == 6)
    {
        if (whiteTurn)
        {
            whiteKingSideCastle_ = false;
            whiteQueenSideCastle_ = false;
        }
        else
        {
            blackKingSideCastle_ = false;
            blackQueenSideCastle_ = false;
        }
    }
    if (type == 2 && fromRow == homeRow)
    {
        if (whiteTurn && fromCol == 7)
            whiteKingSideCastle_ = false;
        if (whiteTurn && fromCol == 0)
            whiteQueenSideCastle_ = false;
        if (!whiteTurn && fromCol == 7)
            blackKingSideCastle_ = false;
        if (!whiteTurn && fromCol == 0)
            blackQueenSideCastle_ = false;
    }
    if (target == 2 && toRow == 7 && toCol == 7)
        whiteKingSideCastle_ = false;
    if (target == 2 && toRow == 7 && toCol == 0)
        whiteQueenSideCastle_ = false;
    if (target == -2 && toRow == 0 && toCol == 7)
        blackKingSideCastle_ = false;
    if (target == -2 && toRow == 0 && toCol == 0)
        blackQueenSideCastle_ = false;

    // En passant can be used only on the next move, so clear the old right.
    enPassantPawnRow_ = -1;
    enPassantPawnCol_ = -1;

    // Save a new en passant right if this move advances a pawn two squares.
    if (type == 1 && std::abs(toRow - fromRow) == 2)
    {
        enPassantPawnRow_ = toRow;
        enPassantPawnCol_ = toCol;
    }

    const auto &keys = zobristKeys();
    zobristHash_ ^= keys.piece[pieceIndex(value)][fromRow * 8 + fromCol];
    if (target) zobristHash_ ^= keys.piece[pieceIndex(target)][toRow * 8 + toCol];
    const int placed = squares[toRow][toCol];
    zobristHash_ ^= keys.piece[pieceIndex(placed)][toRow * 8 + toCol];
    if (enPassant)
        zobristHash_ ^= keys.piece[pieceIndex(-value)][fromRow * 8 + toCol];
    if (castling)
    {
        const int rookFrom = kingSideCastle ? 7 : 0;
        const int rookTo = kingSideCastle ? 5 : 3;
        const int rook = whiteTurn ? 2 : -2;
        zobristHash_ ^= keys.piece[pieceIndex(rook)][homeRow * 8 + rookFrom];
        zobristHash_ ^= keys.piece[pieceIndex(rook)][homeRow * 8 + rookTo];
    }
    zobristHash_ ^= keys.castling[castlingIndex(oldWk, oldWq, oldBk, oldBq)];
    zobristHash_ ^= keys.castling[castlingIndex(whiteKingSideCastle_, whiteQueenSideCastle_,
                                                blackKingSideCastle_, blackQueenSideCastle_)];
    if (oldEpCol >= 0) zobristHash_ ^= keys.enPassant[oldEpCol];
    if (enPassantPawnCol_ >= 0) zobristHash_ ^= keys.enPassant[enPassantPawnCol_];
    return true;
}
bool Board::isKingChecked(bool whiteSide) const
{
    return isKingInCheck(*this, whiteSide);
}

// Stalemate requires no legal moves while the side to move is not in check.
bool Board::isStalemate(bool whiteSide) const
{
    if (isKingInCheck(*this, whiteSide))
        return false;
    return getLegalMoves(whiteSide).empty();
}
// Checkmate requires both check and no legal response.
bool Board::isCheckmate(bool whiteSide) const
{
    if (!isKingInCheck(*this, whiteSide))
        return false;
    return getLegalMoves(whiteSide).empty();
}

// Enumerate legal source/destination pairs, keeping every valid promotion choice.
// Only squares the piece could possibly reach are tested; movePiece() still
// decides whether each one is actually legal.
std::vector<Board::Move> Board::getLegalMoves(bool whiteSide, bool capturesOnly) const
{
    static constexpr int knightSteps[8][2] = {
        {1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};

    std::vector<Move> legalMoves;
    legalMoves.reserve(64);

    for (int fromRow = 0; fromRow < 8; ++fromRow)
    {
        for (int fromCol = 0; fromCol < 8; ++fromCol)
        {
            const int piece = squares[fromRow][fromCol];
            if (piece == 0 || (piece > 0) != whiteSide)
                continue;

            const int type = std::abs(piece);

            // One flag per square, so moves come out in board order.
            bool candidate[8][8] = {};
            const auto add = [&](int col, int row)
            {
                if (col >= 0 && col < 8 && row >= 0 && row < 8)
                    candidate[row][col] = true;
            };

            if (type == 1) // Pawn: one or two forward, or a diagonal capture.
            {
                const int direction = whiteSide ? -1 : 1;
                add(fromCol, fromRow + direction);
                add(fromCol, fromRow + 2 * direction);
                add(fromCol - 1, fromRow + direction);
                add(fromCol + 1, fromRow + direction);
            }
            else if (type == 3) // Knight
            {
                for (const auto &step : knightSteps)
                    add(fromCol + step[0], fromRow + step[1]);
            }
            else // Rook, bishop, queen and king move along the eight directions.
            {
                for (int dx = -1; dx <= 1; ++dx)
                {
                    for (int dy = -1; dy <= 1; ++dy)
                    {
                        if (dx == 0 && dy == 0)
                            continue;

                        const bool diagonal = dx != 0 && dy != 0;
                        if ((type == 2 && diagonal) || (type == 4 && !diagonal))
                            continue;

                        int col = fromCol + dx, row = fromRow + dy;
                        while (col >= 0 && col < 8 && row >= 0 && row < 8)
                        {
                            add(col, row);
                            // The king takes one step; sliders stop at a piece.
                            if (type == 6 || squares[row][col] != 0)
                                break;
                            col += dx;
                            row += dy;
                        }
                    }
                }

                if (type == 6) // Castling
                {
                    add(fromCol - 2, fromRow);
                    add(fromCol + 2, fromRow);
                }
            }

            const std::string from = {char('a' + fromCol), char('8' - fromRow)};
            for (int toRow = 0; toRow < 8; ++toRow)
            {
                for (int toCol = 0; toCol < 8; ++toCol)
                {
                    if (!candidate[toRow][toCol])
                        continue;

                    const bool promotes = type == 1 && toRow == (whiteSide ? 0 : 7);
                    const int target = squares[toRow][toCol];
                    const bool enPassantCandidate = type == 1 && fromCol != toCol && target == 0;
                    if (target != 0 && (target > 0) == whiteSide)
                        continue;
                    if (capturesOnly && !promotes && target == 0 && !enPassantCandidate)
                        continue;

                    const std::string to = {char('a' + toCol), char('8' - toRow)};
                    for (int promotionType = promotes ? 2 : 5;
                         promotionType <= 5; ++promotionType)
                    {
                        Board trial = *this;
                        if (trial.movePiece(from, to, whiteSide, promotionType))
                            legalMoves.push_back({static_cast<std::uint8_t>(fromRow * 8 + fromCol),
                                                  static_cast<std::uint8_t>(toRow * 8 + toCol),
                                                  promotionType});
                    }
                }
            }
        }
    }
    return legalMoves;
}

// Detect common dead positions where neither side can possibly force mate.
// This covers king-only, king plus one minor piece, and same-color bishops.
bool Board::isInsufficientMaterial() const
{
    int minorPieces = 0;
    bool bishopsOnly = true;
    int bishopSquareColor = -1;
    for (int row = 0; row < 8; ++row)
    {
        for (int col = 0; col < 8; ++col)
        {
            const int piece = std::abs(squares[row][col]);
            if (piece == 0 || piece == 6)
                continue;
            if (piece != 3 && piece != 4)
                return false;
            ++minorPieces;
            if (piece == 3)
                bishopsOnly = false;
            if (piece == 4)
            {
                const int squareColor = (row + col) % 2;
                if (bishopSquareColor == -1)
                    bishopSquareColor = squareColor;
                else if (bishopSquareColor != squareColor)
                    bishopsOnly = false;
            }
        }
    }
    return minorPieces <= 1 || (bishopsOnly && minorPieces > 0);
}

std::string Board::positionKey(bool whiteToMove) const
{
    std::string key;
    key.reserve(72);
    for (int row = 0; row < 8; ++row)
        for (int col = 0; col < 8; ++col)
            key.push_back(static_cast<char>('0' + squares[row][col] + 6));
    key.push_back(whiteToMove ? 'w' : 'b');
    key.push_back(whiteKingSideCastle_ ? 'K' : '-');
    key.push_back(whiteQueenSideCastle_ ? 'Q' : '-');
    key.push_back(blackKingSideCastle_ ? 'k' : '-');
    key.push_back(blackQueenSideCastle_ ? 'q' : '-');
    bool legalEnPassant = false;
    int enPassantTargetRow = -1;
    if (enPassantPawnRow_ >= 0)
    {
        const int pawnCode = whiteToMove ? 1 : -1;
        enPassantTargetRow = enPassantPawnRow_ + (whiteToMove ? -1 : 1);
        for (int fromCol = enPassantPawnCol_ - 1; fromCol <= enPassantPawnCol_ + 1; fromCol += 2)
        {
            if (fromCol < 0 || fromCol > 7 || squares[enPassantPawnRow_][fromCol] != pawnCode)
                continue;
            const std::string from = {char('a' + fromCol), char('8' - enPassantPawnRow_)};
            const std::string to = {char('a' + enPassantPawnCol_), char('8' - enPassantTargetRow)};
            Board trial = *this;
            if (trial.movePiece(from, to, whiteToMove))
            {
                legalEnPassant = true;
                break;
            }
        }
    }
    if (legalEnPassant)
    {
        key.push_back(static_cast<char>('a' + enPassantPawnCol_));
        key.push_back(static_cast<char>('8' - enPassantTargetRow));
    }
    else
    {
        key += "--";
    }
    return key;
}
bool Board::loadFen(const std::string &fen, bool &whiteToMove)
{
    std::istringstream in(fen);
    std::string placement, side = "w", castling = "-", enPassant = "-";
    if (!(in >> placement))
        return false;
    in >> side >> castling >> enPassant;

    if (side != "w" && side != "b")
        return false;
    if (castling.find_first_not_of("KQkq-") != std::string::npos)
        return false;

    int parsed[8][8] = {};
    int kings[2] = {0, 0};
    int row = 0, col = 0;
    for (const char ch : placement)
    {
        if (ch == '/')
        {
            if (col != 8 || row >= 7)
                return false;
            ++row;
            col = 0;
        }
        else if (ch >= '1' && ch <= '8')
        {
            col += ch - '0';
            if (col > 8)
                return false;
        }
        else
        {
            int type = 0;
            switch (std::tolower(static_cast<unsigned char>(ch)))
            {
            case 'p': type = 1; break;
            case 'r': type = 2; break;
            case 'n': type = 3; break;
            case 'b': type = 4; break;
            case 'q': type = 5; break;
            case 'k': type = 6; break;
            default: return false;
            }
            if (col > 7)
                return false;
            const bool white = std::isupper(static_cast<unsigned char>(ch)) != 0;
            if (type == 6)
                ++kings[white ? 0 : 1];
            parsed[row][col++] = white ? type : -type;
        }
    }
    if (row != 7 || col != 8 || kings[0] != 1 || kings[1] != 1)
        return false;

    // The en passant square is the square behind the pawn that just moved two
    // squares. The board stores the pawn itself, so step back to it. The right
    // is dropped if the expected pawn is not actually there.
    int pawnRow = -1, pawnCol = -1;
    if (enPassant != "-")
    {
        if (enPassant.size() != 2 || enPassant[0] < 'a' || enPassant[0] > 'h' ||
            (enPassant[1] != '3' && enPassant[1] != '6'))
            return false;
        const bool whitePawnMoved = enPassant[1] == '3';
        const int r = whitePawnMoved ? 4 : 3;
        const int c = enPassant[0] - 'a';
        if (parsed[r][c] == (whitePawnMoved ? 1 : -1))
        {
            pawnRow = r;
            pawnCol = c;
        }
    }

    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c)
            squares[r][c] = parsed[r][c];

    whiteKingSideCastle_ = castling.find('K') != std::string::npos;
    whiteQueenSideCastle_ = castling.find('Q') != std::string::npos;
    blackKingSideCastle_ = castling.find('k') != std::string::npos;
    blackQueenSideCastle_ = castling.find('q') != std::string::npos;
    enPassantPawnRow_ = pawnRow;
    enPassantPawnCol_ = pawnCol;
    recomputeHash();
    whiteToMove = side == "w";
    return true;
}
