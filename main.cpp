#include <cstdlib>
#include <algorithm>
#include <cctype>
#include <string>
#include "raylib.h"
#include "Board.h"
#include "Bot.h"
#include <iostream>
#include <vector>
#include <unordered_map>
#include "Piece.h"

// Accepts a piece name or letter without treating uppercase and lowercase differently.
int promotionTypeFromInput(const std::string &input)
{
    std::string choice = input;
    std::transform(choice.begin(), choice.end(), choice.begin(),
                   [](unsigned char ch)
                   { return static_cast<char>(std::tolower(ch)); });

    if (choice == "q" || choice == "queen")
        return 5;
    if (choice == "r" || choice == "rook")
        return 2;
    if (choice == "b" || choice == "bishop")
        return 4;
    if (choice == "k" || choice == "n" || choice == "knight")
        return 3;
    return 0;
}

// Converts the internal piece code to the name used in move history.
std::string promotionTypeName(int type)
{
    switch (type)
    {
    case 2:
        return "Rook";
    case 3:
        return "Knight";
    case 4:
        return "Bishop";
    case 5:
        return "Queen";
    default:
        return "Unknown";
    }
}

// Initialize the window and run a selected chess game mode.
int main()
{
    const int SIZE = 120; // Pixel width and height of each board square.
    Board board;
    RandomBot bot;
    bool gameStarted = false;
    bool modeSelected = false;
    bool playAgainstBot = true;
    bool humanWhite = true;
    bool whiteTurn = true; // White moves first; this switches after a valid move.
    bool gameOver = false;
    std::string gameOverMessage;
    std::string from;           // Algebraic name of the selected square; empty means none selected.
    bool legalMoves[8][8] = {}; // Legal destination squares for the selected piece.
    bool promotionPending = false;
    bool promotionError = false;
    std::string enPassantPawnSquare;
    std::string promotionFrom;
    std::string promotionTo;
    std::string promotionInput;

    // Create an 8-by-8 window and configure drawing resources.
    InitWindow(SIZE * 8, SIZE * 8, "Chess");
    SetTargetFPS(60);
    // Use one high-resolution font for labels and overlays, filtered for smaller drawing sizes.
    Font labelFont = LoadFontEx("C:/Windows/Fonts/arial.ttf", 64, nullptr, 0);
    GenTextureMipmaps(&labelFont.texture);
    SetTextureFilter(labelFont.texture, TEXTURE_FILTER_TRILINEAR);
    std::vector<std::string> history; // Successful moves, in the order they were played.
    std::unordered_map<std::string, int> positionCounts;
    int halfmoveClock ;
    positionCounts[board.positionKey(whiteTurn)] = 1;
    const std::string types = "PRNBQK"; // Piece image letters in board-code order (1 through 6).
    Texture2D textures[2][6];           // First index: white (0) or black (1); second: piece type.

    // Load each side's six piece images from the pieces directory.
    for (int i = 0; i < 6; i++)
    {
        textures[0][i] = LoadTexture(("pieces/w" + types.substr(i, 1) + ".png").c_str());
        textures[1][i] = LoadTexture(("pieces/b" + types.substr(i, 1) + ".png").c_str());
        // Smooth the high-resolution piece images as they are reduced to fit their squares.
        SetTextureFilter(textures[0][i], TEXTURE_FILTER_BILINEAR);
        SetTextureFilter(textures[1][i], TEXTURE_FILTER_BILINEAR);
    }

    // Apply a validated move, update its history entry, then check the new side to move.
    auto isEnPassantMove = [&](const std::string &moveFrom, const std::string &moveTo)
    {
        if (enPassantPawnSquare.size() != 2 || moveFrom.size() != 2 || moveTo.size() != 2)
            return false;

        const int fromCol = moveFrom[0] - 'a';
        const int fromRow = '8' - moveFrom[1];
        const int toCol = moveTo[0] - 'a';
        const int toRow = '8' - moveTo[1];
        const int pawnCol = enPassantPawnSquare[0] - 'a';
        const int pawnRow = '8' - enPassantPawnSquare[1];
        if (fromCol < 0 || fromCol > 7 || fromRow < 0 || fromRow > 7 ||
            toCol < 0 || toCol > 7 || toRow < 0 || toRow > 7 ||
            pawnCol < 0 || pawnCol > 7 || pawnRow < 0 || pawnRow > 7)
            return false;

        const int direction = whiteTurn ? -1 : 1;
        return board.squares[fromRow][fromCol] == (whiteTurn ? 1 : -1) &&
               board.squares[toRow][toCol] == 0 &&
               board.squares[pawnRow][pawnCol] == (whiteTurn ? -1 : 1) &&
               fromRow == pawnRow && toRow == pawnRow + direction &&
               toCol == pawnCol && std::abs(fromCol - toCol) == 1;
    };

    auto finishMove = [&](const std::string &moveFrom, const std::string &moveTo,
                          int promotionType)
    {
        const int fromCol = moveFrom[0] - 'a';
        const int fromRow = '8' - moveFrom[1];
        const int toCol = moveTo[0] - 'a';
        const int toRow = '8' - moveTo[1];
        const int type = std::abs(board.squares[fromRow][fromCol]);
        const std::string movedPieceName = getPieceName(board.squares[fromRow][fromCol]);
        const int homeRow = whiteTurn ? 7 : 0;
        const bool kingSideCastle = type == 6 && fromRow == homeRow && fromCol == 4 &&
                                    toRow == homeRow && toCol == 6;
        const bool queenSideCastle = type == 6 && fromRow == homeRow && fromCol == 4 &&
                                     toRow == homeRow && toCol == 2;
        const bool promotes = type == 1 && toRow == (whiteTurn ? 0 : 7);
        const bool moverWasWhite = whiteTurn;
        const bool movedKing = type == 6;
        const bool enPassantCapture = isEnPassantMove(moveFrom, moveTo);
        const bool didCapture = std::abs(board.squares[toRow][toCol]) != 0 || enPassantCapture;
        const std::string capturedPiece = enPassantCapture ? "Pawn" : getPieceName(board.squares[toRow][toCol]);
        const bool pawnDoubleStep = type == 1 && std::abs(toRow - fromRow) == 2;

        // Leave history and turn state unchanged when the attempted move is illegal.
        if (!board.movePiece(moveFrom, moveTo, whiteTurn, promotionType))
            return false;

        enPassantPawnSquare = pawnDoubleStep ? moveTo : "";

        if (board.isCheckmate(!whiteTurn))
            history.push_back("Checkmate " + movedPieceName + " (" + moveFrom + " to " + moveTo + ")");
        else if (kingSideCastle)
            history.push_back("Castling King Side");
        else if (queenSideCastle)
            history.push_back("Castling Queen Side");
        else if (promotes)
            history.push_back("Pawn promotes to " + promotionTypeName(promotionType) +
                              " (" + moveFrom + " to " + moveTo + ")");
        else if (enPassantCapture)
            history.push_back(movedPieceName + " Captures Pawn en passant (" +
                              moveFrom + " to " + moveTo + ")");
        else if (didCapture)
            history.push_back(movedPieceName + " Captures " + capturedPiece + " (" + moveFrom + " to " + moveTo + ")");
        else
            history.push_back(movedPieceName + " (" + moveFrom + " to " + moveTo + ")");

        std::cout << history.size() << ". " << (moverWasWhite ? "White: " : "Black: ")
                  << history.back() << std::endl;
        whiteTurn = !whiteTurn;

        const int repetitionCount = ++positionCounts[board.positionKey(whiteTurn)];

        if (didCapture || type == 1)
        {
            halfmoveClock  = 0;
        }
        else
        {
            ++halfmoveClock ;
        }    

        // The new side to move loses by checkmate, or draws by stalemate if it has no legal reply.
        if (board.isCheckmate(whiteTurn))
        {
            gameOver = true;
            gameOverMessage = whiteTurn ? "Black wins by checkmate!"
                                        : "White wins by checkmate!";
        }
        else if (board.isStalemate(whiteTurn))
        {
            gameOver = true;
            gameOverMessage = "Draw by stalemate!";
        }
        else if (board.isInsufficientMaterial())
        {
            gameOver = true;
            gameOverMessage = "Draw: insufficient material!";
        }
        else if (repetitionCount >= 5)
        {
            gameOver = true;
            gameOverMessage = "Draw by fivefold repetition!";
        }
        else if (halfmoveClock  >= 50)
        {
            gameOver = true;
            gameOverMessage = "Draw after 50-moves rule!";
        }
        return true;
    };

    // Cache legal destinations for the selected piece so the draw loop can highlight them.
    auto refreshLegalMoves = [&]()
    {
        for (int row = 0; row < 8; ++row)
            for (int col = 0; col < 8; ++col)
                legalMoves[row][col] = false;

        // Test moves on board copies; movePiece checks piece rules and king safety without changing the game.
        if (from.size() != 2)
            return;
        const int fromCol = from[0] - 'a';
        const int fromRow = '8' - from[1];
        if (fromCol < 0 || fromCol > 7 || fromRow < 0 || fromRow > 7)
            return;

        for (int toRow = 0; toRow < 8; ++toRow)
        {
            for (int toCol = 0; toCol < 8; ++toCol)
            {
                const std::string to = {char('a' + toCol), char('8' - toRow)};
                Board trial = board;
                if (trial.movePiece(from, to, whiteTurn, 5))
                    legalMoves[toRow][toCol] = true;
            }
        }
    };

    // Run the input and drawing loop until the user closes the window.
    while (!WindowShouldClose())
    {
        if (gameStarted && playAgainstBot && !gameOver && !promotionPending && whiteTurn != humanWhite)
        {
            std::string botFrom, botTo;
            if (bot.chooseMove(board, whiteTurn, botFrom, botTo))
                finishMove(botFrom, botTo, 5);
        }

        // Convert the mouse position to a board row and column.
        int col = GetMouseX() / SIZE, row = GetMouseY() / SIZE;

        // Restart the game when the game-over button is clicked.
        const int restartButtonX = SIZE * 2;
        const int restartButtonY = SIZE * 3 + SIZE / 2;
        const int restartButtonWidth = SIZE * 4;
        const int restartButtonHeight = SIZE;
        if (gameOver && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
            GetMouseX() >= restartButtonX &&
            GetMouseX() < restartButtonX + restartButtonWidth &&
            GetMouseY() >= restartButtonY &&
            GetMouseY() < restartButtonY + restartButtonHeight)
        {
            // Reset the chess position and interface state for a fresh game.
            board = Board();
            whiteTurn = true;
            gameOver = false;
            gameOverMessage.clear();
            from.clear();
            history.clear();
            positionCounts.clear();
            positionCounts[board.positionKey(whiteTurn)] = 1;
            halfmoveClock  = 0;
            promotionPending = false;
            promotionError = false;
            enPassantPawnSquare.clear();
            promotionFrom.clear();
            promotionTo.clear();
            promotionInput.clear();
        }
        if (!gameStarted && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            const int choiceY = SIZE * 3;
            if (!modeSelected && GetMouseY() >= choiceY && GetMouseY() < choiceY + SIZE)
            {
                if (GetMouseX() >= SIZE && GetMouseX() < SIZE * 3)
                {
                    playAgainstBot = true;
                    modeSelected = true;
                }
                else if (GetMouseX() >= SIZE * 5 && GetMouseX() < SIZE * 7)
                {
                    playAgainstBot = false;
                    humanWhite = true;
                    gameStarted = true;
                }
            }
            else if (modeSelected && GetMouseY() >= choiceY && GetMouseY() < choiceY + SIZE)
            {
                if (GetMouseX() >= SIZE && GetMouseX() < SIZE * 3)
                {
                    humanWhite = true;
                    gameStarted = true;
                }
                else if (GetMouseX() >= SIZE * 5 && GetMouseX() < SIZE * 7)
                {
                    humanWhite = false;
                    gameStarted = true;
                }
            }
        }
        // Handle a left click only when it lands inside the board.
        if (gameStarted && (!playAgainstBot || whiteTurn == humanWhite) && !gameOver && !promotionPending && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
            col >= 0 && col < 8 && row >= 0 && row < 8)
        {
            // Convert the clicked array position to algebraic notation (for example, e2).
            std::string square = {char('a' + col), char('8' - row)};
            int p = board.squares[row][col];
            bool own = whiteTurn ? p > 0 : p < 0; // Is this piece controlled by the active side?

            // Clicking the matching corner rook while the king is selected
            // requests castling. Board::movePiece still validates the rules.
            bool castlingByRookClick = false;
            if (own && !from.empty())
            {
                int fromCol = from[0] - 'a';
                int fromRow = '8' - from[1];
                int selectedPiece = board.squares[fromRow][fromCol];
                int homeRow = whiteTurn ? 7 : 0;
                int rookCode = whiteTurn ? 2 : -2;

                if (std::abs(selectedPiece) == 6 && fromCol == 4 && fromRow == homeRow &&
                    p == rookCode && row == homeRow && (col == 0 || col == 7))
                {
                    square = {char('a' + (col == 7 ? 6 : 2)), char('8' - homeRow)};
                    castlingByRookClick = true;
                }
            }

            if (own && !castlingByRookClick)
            {
                // Clicking one of the active side's pieces selects it as the move source.
                from = square;
                // Refresh cached destinations whenever the selected piece changes.
                refreshLegalMoves();
            }
            else if (!from.empty())
            {
                int fromCol = from[0] - 'a';
                int fromRow = '8' - from[1];
                const int toRow = '8' - square[1];
                const bool promotes = std::abs(board.squares[fromRow][fromCol]) == 1 &&
                                      toRow == (whiteTurn ? 0 : 7);

                if (promotes)
                {
                    // Confirm this pawn move is legal before asking for a promotion piece.
                    Board trial = board;
                    if (trial.movePiece(from, square, whiteTurn, 5))
                    {
                        promotionPending = true;
                        promotionError = false;
                        promotionFrom = from;
                        promotionTo = square;
                        promotionInput.clear();
                    }
                    else
                        from.clear();
                }
                else
                {
                    finishMove(from, square, 5);
                    from.clear();
                }
            }
        }

        // Read the promotion choice as editable text until the player confirms or cancels.
        if (promotionPending)
        {
            int character = GetCharPressed();
            while (character > 0)
            {
                if (((character >= 'A' && character <= 'Z') ||
                     (character >= 'a' && character <= 'z')) &&
                    promotionInput.size() < 12)
                {
                    promotionInput.push_back(static_cast<char>(character));
                    promotionError = false;
                }
                character = GetCharPressed();
            }

            if (IsKeyPressed(KEY_BACKSPACE) && !promotionInput.empty())
            {
                promotionInput.pop_back();
                promotionError = false;
            }

            if (IsKeyPressed(KEY_DELETE))
            {
                promotionPending = false;
                promotionInput.clear();
                from.clear();
            }
            else if (IsKeyPressed(KEY_ENTER))
            {
                const int promotionType = promotionTypeFromInput(promotionInput);
                if (promotionType == 0)
                {
                    promotionInput.clear();
                    promotionError = true;
                }
                else if (finishMove(promotionFrom, promotionTo, promotionType))
                {
                    promotionPending = false;
                    promotionInput.clear();
                    from.clear();
                }
                else
                {
                    promotionInput.clear();
                    promotionError = true;
                }
            }
        }

        // Draw the board, square labels, and pieces for this frame.
        BeginDrawing();
        for (int r = 0; r < 8; r++)
        {
            for (int c = 0; c < 8; c++)
            {
                // Use alternating colors, then mark the currently selected square yellow.
                Color color = (r + c) % 2 == 0 ? BEIGE : Color{96, 80, 64, 255};
                if (!from.empty() && c == from[0] - 'a' && r == '8' - from[1])
                    color = YELLOW;
                DrawRectangle(c * SIZE, r * SIZE, SIZE, SIZE, color);
                // Tint legal destinations; capture targets also get an outline over the piece.
                if (!from.empty() && legalMoves[r][c])
                    DrawRectangle(c * SIZE, r * SIZE, SIZE, SIZE, Fade(YELLOW, 0.35f));

                // Put rank numbers along the left edge and file letters on the top and bottom edges.
                if (c == 0)
                {
                    const char *rank = TextFormat("%c", '8' - r);
                    Vector2 rankSize = MeasureTextEx(labelFont, rank, 20, 0);
                    Vector2 rankPosition = {3, (r + 1) * SIZE - rankSize.y - 1};
                    DrawTextEx(labelFont, rank, rankPosition, 20, 0, BLACK);
                }
                if (r == 0 || r == 7)
                {
                    const char *file = TextFormat("%c", 'a' + c);
                    Vector2 fileSize = MeasureTextEx(labelFont, file, 20, 0);
                    const float fileY = r == 0 ? r * SIZE + 1 : (r + 1) * SIZE - fileSize.y - 1;
                    Vector2 filePosition = {(c + 1) * SIZE - fileSize.x - 3, fileY};
                    DrawTextEx(labelFont, file, filePosition, 20, 0, BLACK);
                }

                int p = board.squares[r][c];
                if (p == 0)
                    continue; // Empty squares have no piece image to draw.

                // Convert the board code into texture indices: side and piece type.
                int color_index = p > 0 ? 0 : 1;
                int type_index = std::abs(p) - 1;
                float scale = (std::abs(p) == 1) ? 0.55f : 0.70f; // Pawns are slightly smaller.
                float pieceSize = SIZE * scale;
                float margin = (SIZE - pieceSize) / 2; // Center the image within its square.

                Vector2 piecePos = {c * SIZE + margin, r * SIZE + margin};
                Texture2D tex = textures[color_index][type_index];
                DrawTextureEx(tex, piecePos, 0.0f, pieceSize / tex.width, WHITE);
                // Draw capture borders after the piece so the target remains easy to see.
                if (!from.empty() && legalMoves[r][c] && board.squares[r][c] != 0)
                {
                    Rectangle target = {(float)(c * SIZE), (float)(r * SIZE), (float)SIZE, (float)SIZE};
                    DrawRectangleLinesEx(target, 4, YELLOW);
                }
            }
        }
        if (!gameStarted)
        {
            DrawRectangle(0, 0, SIZE * 8, SIZE * 8, Fade(BLACK, 0.88f));
            const char *prompt = modeSelected ? "Choose your side" : "Choose game mode";
            Vector2 promptSize = MeasureTextEx(labelFont, prompt, 40, 0);
            DrawTextEx(labelFont, prompt, {(SIZE * 8 - promptSize.x) / 2, 250}, 40, 0, WHITE);
            const Rectangle whiteButton = {(float)SIZE, (float)(SIZE * 3),
                                           (float)(SIZE * 2), (float)SIZE};
            const Rectangle blackButton = {(float)(SIZE * 5), (float)(SIZE * 3),
                                           (float)(SIZE * 2), (float)SIZE};
            const Vector2 mousePosition = GetMousePosition();
            DrawRectangleRec(whiteButton,
                             CheckCollisionPointRec(mousePosition, whiteButton) ? GRAY : DARKGRAY);
            DrawRectangleRec(blackButton,
                             CheckCollisionPointRec(mousePosition, blackButton) ? GRAY : DARKGRAY);
            const char *whiteLabel = modeSelected ? "White" : "Play vs Bot";
            Vector2 whiteLabelSize = MeasureTextEx(labelFont, whiteLabel, 40, 0);
            DrawTextEx(labelFont, whiteLabel,
                       {SIZE + (SIZE * 2 - whiteLabelSize.x) / 2,
                        SIZE * 3 + (SIZE - whiteLabelSize.y) / 2},
                       40, 0, WHITE);
            const char *blackLabel = modeSelected ? "Black" : "2 Players";
            Vector2 blackLabelSize = MeasureTextEx(labelFont, blackLabel, 40, 0);
            DrawTextEx(labelFont, blackLabel,
                       {SIZE * 5 + (SIZE * 2 - blackLabelSize.x) / 2,
                        SIZE * 3 + (SIZE - blackLabelSize.y) / 2},
                       40, 0, WHITE);
        }
        // Cover the board with a modal chooser while the pawn promotion awaits a piece choice.
        if (gameStarted && promotionPending)
        {
            DrawRectangle(0, 0, SIZE * 8, SIZE * 8, Fade(BLACK, 0.94f));
            auto drawCenteredPrompt = [&](const std::string &text, float y, Color color)
            {
                Vector2 textSize = MeasureTextEx(labelFont, text.c_str(), 32, 0);
                Vector2 textPosition = {(SIZE * 8 - textSize.x) / 2, y};
                DrawTextEx(labelFont, text.c_str(), textPosition, 32, 0, color);
            };

            drawCenteredPrompt("Choose: Queen, Rook, Bishop, or Knight", 300, WHITE);
            drawCenteredPrompt("Type the name or initial: Q, R, B, K (N also works)", 350, WHITE);
            drawCenteredPrompt("Choice: " + promotionInput, 410, YELLOW);
            drawCenteredPrompt("Press Enter to promote; Delete cancels", 460, LIGHTGRAY);
            if (promotionError)
                drawCenteredPrompt("Invalid choice. Try Queen, Rook, Bishop, or Knight.",
                                   510, RED);
        }
        // Show the result and restart control after the game ends.
        else if (gameOver)
        {
            DrawRectangle(0, 0, SIZE * 8, 48, BLACK);
            Vector2 messageSize = MeasureTextEx(labelFont, gameOverMessage.c_str(), 32, 0);
            Vector2 messagePosition = {(SIZE * 8 - messageSize.x) / 2,
                                       (48 - messageSize.y) / 2};
            DrawTextEx(labelFont, gameOverMessage.c_str(), messagePosition, 32, 0, WHITE);

            const int buttonX = SIZE * 2;
            const int buttonY = restartButtonY;
            const int buttonWidth = SIZE * 4;
            const int buttonHeight = SIZE;
            const Rectangle buttonBounds = {(float)buttonX, (float)buttonY,
                                            (float)buttonWidth, (float)buttonHeight};
            const bool buttonHovered = CheckCollisionPointRec(GetMousePosition(), buttonBounds);
            DrawRectangle(buttonX, buttonY, buttonWidth, buttonHeight,
                          buttonHovered ? GRAY : BLACK);
            DrawRectangleLines(buttonX, buttonY, buttonWidth, buttonHeight, WHITE);
            const char *restartText = "Restart";
            Vector2 restartSize = MeasureTextEx(labelFont, restartText, 32, 0);
            Vector2 restartPosition = {buttonX + (buttonWidth - restartSize.x) / 2,
                                       buttonY + (buttonHeight - restartSize.y) / 2};
            DrawTextEx(labelFont, restartText, restartPosition, 32, 0, WHITE);
        }
        EndDrawing();
    }

    // Release GPU textures and the shared font before closing the raylib window.
    for (int color = 0; color < 2; color++)
        for (int i = 0; i < 6; i++)
            UnloadTexture(textures[color][i]);
    UnloadFont(labelFont);
    CloseWindow();

    // Release drawing resources before printing the final move record.
    // Print the completed move list after the game window closes.
    std::cout << "\nMoves played:\n";
    for (std::size_t i = 0; i < history.size(); i++)
    {
        std::cout << i + 1 << ". " << (i % 2 == 0 ? "White: " : "Black: ")
                  << history[i] << "\n";
    }
    return 0;
}
