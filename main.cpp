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
#include "Net.h"

// Render the board and every game interface overlay for the current frame.
void display(const Board &board, const Texture2D (&textures)[2][6], Font labelFont,
                    int SIZE, int BOARD_SIZE, int MOVE_PANEL_WIDTH, bool flipBoard,
                    const std::string &from, const bool (&legalMoves)[8][8],
                    const std::vector<std::string> &history, bool online, bool gameStarted,
                    bool promotionPending, const std::string &promotionInput, bool promotionError,
                    bool gameOver, const std::string &gameOverMessage, int restartButtonY,
                    bool modeChosen)
{

        // Draw the board, square labels, and pieces for this frame.
        BeginDrawing();
        ClearBackground(Color{28, 28, 28, 255});
        for (int screenR = 0; screenR < 8; screenR++)
        {
            for (int screenC = 0; screenC < 8; screenC++)
            {
                const int r = flipBoard ? 7 - screenR : screenR;
                const int c = flipBoard ? 7 - screenC : screenC;
                Color color = (r + c) % 2 == 0 ? BEIGE : Color{96, 80, 64, 255};
                if (!from.empty() && c == from[0] - 'a' && r == '8' - from[1])
                    color = YELLOW;
                DrawRectangle(screenC * SIZE, screenR * SIZE, SIZE, SIZE, color);
                if (!from.empty() && legalMoves[r][c])
                    DrawRectangle(screenC * SIZE, screenR * SIZE, SIZE, SIZE, Fade(YELLOW, 0.35f));

                if (screenC == 0)
                {
                    const char *rank = TextFormat("%c", '8' - r);
                    Vector2 rankSize = MeasureTextEx(labelFont, rank, 20, 0);
                    Vector2 rankPosition = {3, (screenR + 1) * SIZE - rankSize.y - 1};
                    DrawTextEx(labelFont, rank, rankPosition, 20, 0, BLACK);
                }
                if (screenR == 0 || screenR == 7)
                {
                    const char *file = TextFormat("%c", 'a' + c);
                    Vector2 fileSize = MeasureTextEx(labelFont, file, 20, 0);
                    const float fileY = screenR == 0 ? screenR * SIZE + 1 : (screenR + 1) * SIZE - fileSize.y - 1;
                    Vector2 filePosition = {(screenC + 1) * SIZE - fileSize.x - 3, fileY};
                    DrawTextEx(labelFont, file, filePosition, 20, 0, BLACK);
                }

                int p = board.squares[r][c];
                if (p == 0)
                    continue;
                int color_index = p > 0 ? 0 : 1;
                int type_index = std::abs(p) - 1;
                float scale = (std::abs(p) == 1) ? 0.55f : 0.70f;
                float pieceSize = SIZE * scale;
                float margin = (SIZE - pieceSize) / 2;
                Vector2 piecePos = {screenC * SIZE + margin, screenR * SIZE + margin};
                Texture2D tex = textures[color_index][type_index];
                DrawTextureEx(tex, piecePos, 0.0f, pieceSize / tex.width, WHITE);
                if (!from.empty() && legalMoves[r][c] && board.squares[r][c] != 0)
                {
                    Rectangle target = {(float)(screenC * SIZE), (float)(screenR * SIZE), (float)SIZE, (float)SIZE};
                    DrawRectangleLinesEx(target, 4, YELLOW);
                }
            }
        }
        const int panelX = BOARD_SIZE;
        DrawRectangle(panelX, 0, MOVE_PANEL_WIDTH, BOARD_SIZE, Color{35, 35, 35, 255});
        DrawTextEx(labelFont, "Moves", {panelX + 18.0f, 18.0f}, 32, 0, RAYWHITE);
        DrawLine(panelX + 16, 60, panelX + MOVE_PANEL_WIDTH - 16, 60, GRAY);
        const int lineHeight = 30;
        // Keep the most recent full turns visible when the move list gets long.
        const std::size_t totalTurns = (history.size() + 1) / 2;
        const int visibleTurns = (BOARD_SIZE - 84) / lineHeight;
        const std::size_t firstTurn = totalTurns > static_cast<std::size_t>(visibleTurns)
                                          ? totalTurns - visibleTurns
                                          : 0;
        for (std::size_t turn = firstTurn; turn < totalTurns; ++turn)
        {
            const std::size_t whiteIndex = turn * 2;
            std::string moveText = std::to_string(turn + 1) + ". " + history[whiteIndex];
            if (whiteIndex + 1 < history.size())
                moveText += "  " + history[whiteIndex + 1];
            if (moveText.size() > 32)
                moveText = moveText.substr(0, 29) + "...";
            const int y = 72 + static_cast<int>(turn - firstTurn) * lineHeight;
            DrawTextEx(labelFont, moveText.c_str(), {panelX + 16.0f, static_cast<float>(y)},
                       18, 0, WHITE);
        }
        if (online && !gameStarted)
        {
            DrawRectangle(0, 0, SIZE * 8, SIZE * 8, Fade(BLACK, 0.88f));
            DrawTextEx(labelFont, "Waiting for your friend...", {250, 450}, 40, 0, WHITE);
        }
        else if (!modeChosen)
        {
            DrawRectangle(0, 0, SIZE * 8, SIZE * 8, Fade(BLACK, 0.88f));
            const char *prompt = "Choose game mode";
            Vector2 promptSize = MeasureTextEx(labelFont, prompt, 40, 0);
            DrawTextEx(labelFont, prompt, {(SIZE * 8 - promptSize.x) / 2, 250}, 40, 0, WHITE);
            const Rectangle botButton = {(float)SIZE, (float)(SIZE * 3), (float)(SIZE * 2), (float)SIZE};
            const Rectangle onlineButton = {(float)(SIZE * 5), (float)(SIZE * 3), (float)(SIZE * 2), (float)SIZE};
            const Vector2 mousePosition = GetMousePosition();
            DrawRectangleRec(botButton, CheckCollisionPointRec(mousePosition, botButton) ? GRAY : DARKGRAY);
            DrawRectangleRec(onlineButton, CheckCollisionPointRec(mousePosition, onlineButton) ? GRAY : DARKGRAY);
            const char *botLabel = "Bot";
            Vector2 botSize = MeasureTextEx(labelFont, botLabel, 40, 0);
            DrawTextEx(labelFont, botLabel,
                       {SIZE + (SIZE * 2 - botSize.x) / 2, SIZE * 3 + (SIZE - botSize.y) / 2}, 40, 0, WHITE);
            const char *onlineLabel = "Online";
            Vector2 onlineSize = MeasureTextEx(labelFont, onlineLabel, 40, 0);
            DrawTextEx(labelFont, onlineLabel,
                       {SIZE * 5 + (SIZE * 2 - onlineSize.x) / 2, SIZE * 3 + (SIZE - onlineSize.y) / 2}, 40, 0, WHITE);
        }
        else if (!gameStarted)
        {
            DrawRectangle(0, 0, SIZE * 8, SIZE * 8, Fade(BLACK, 0.88f));
            const char *prompt = "Choose your side";
            Vector2 promptSize = MeasureTextEx(labelFont, prompt, 40, 0);
            DrawTextEx(labelFont, prompt, {(SIZE * 8 - promptSize.x) / 2, 250}, 40, 0, WHITE);
            const Rectangle whiteButton = {(float)SIZE, (float)(SIZE * 3), (float)(SIZE * 2), (float)SIZE};
            const Rectangle blackButton = {(float)(SIZE * 5), (float)(SIZE * 3), (float)(SIZE * 2), (float)SIZE};
            const Vector2 mousePosition = GetMousePosition();
            DrawRectangleRec(whiteButton, CheckCollisionPointRec(mousePosition, whiteButton) ? GRAY : DARKGRAY);
            DrawRectangleRec(blackButton, CheckCollisionPointRec(mousePosition, blackButton) ? GRAY : DARKGRAY);
            const char *whiteLabel = "White";
            Vector2 whiteLabelSize = MeasureTextEx(labelFont, whiteLabel, 40, 0);
            DrawTextEx(labelFont, whiteLabel,
                       {SIZE + (SIZE * 2 - whiteLabelSize.x) / 2, SIZE * 3 + (SIZE - whiteLabelSize.y) / 2},
                       40, 0, WHITE);
            const char *blackLabel = "Black";
            Vector2 blackLabelSize = MeasureTextEx(labelFont, blackLabel, 40, 0);
            DrawTextEx(labelFont, blackLabel,
                       {SIZE * 5 + (SIZE * 2 - blackLabelSize.x) / 2, SIZE * 3 + (SIZE - blackLabelSize.y) / 2},
                       40, 0, WHITE);
        }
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
                drawCenteredPrompt("Invalid choice. Try Queen, Rook, Bishop, or Knight.", 510, RED);
        }
        else if (gameOver)
        {
            DrawRectangle(0, 0, SIZE * 8, 48, BLACK);
            Vector2 messageSize = MeasureTextEx(labelFont, gameOverMessage.c_str(), 32, 0);
            Vector2 messagePosition = {(SIZE * 8 - messageSize.x) / 2, (48 - messageSize.y) / 2};
            DrawTextEx(labelFont, gameOverMessage.c_str(), messagePosition, 32, 0, WHITE);
            const int buttonX = SIZE * 2;
            const int buttonY = restartButtonY;
            const int buttonWidth = SIZE * 4;
            const int buttonHeight = SIZE;
            const Rectangle buttonBounds = {(float)buttonX, (float)buttonY, (float)buttonWidth, (float)buttonHeight};
            const bool buttonHovered = CheckCollisionPointRec(GetMousePosition(), buttonBounds);
            DrawRectangle(buttonX, buttonY, buttonWidth, buttonHeight, buttonHovered ? GRAY : BLACK);
            DrawRectangleLines(buttonX, buttonY, buttonWidth, buttonHeight, WHITE);
            const char *restartText = "Restart";
            Vector2 restartSize = MeasureTextEx(labelFont, restartText, 32, 0);
            Vector2 restartPosition = {buttonX + (buttonWidth - restartSize.x) / 2,
                                       buttonY + (buttonHeight - restartSize.y) / 2};
            DrawTextEx(labelFont, restartText, restartPosition, 32, 0, WHITE);
        }
        EndDrawing();

}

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

// Cache legal destinations for the selected piece so the display can highlight them.
void refreshLegalMoves(const Board &board, bool whiteTurn, const std::string &from,
                       bool (&legalMoves)[8][8])
{
    for (int row = 0; row < 8; ++row)
        for (int col = 0; col < 8; ++col)
            legalMoves[row][col] = false;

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
}
bool isEnPassantMove(const Board &board, bool whiteTurn, const std::string &enPassantPawnSquare,
                    const std::string &moveFrom, const std::string &moveTo)
{
    if (enPassantPawnSquare.size() != 2 || moveFrom.size() != 2 || moveTo.size() != 2)
        return false;
    const int fromCol = moveFrom[0] - 'a', fromRow = '8' - moveFrom[1];
    const int toCol = moveTo[0] - 'a', toRow = '8' - moveTo[1];
    const int pawnCol = enPassantPawnSquare[0] - 'a', pawnRow = '8' - enPassantPawnSquare[1];
    if (fromCol < 0 || fromCol > 7 || fromRow < 0 || fromRow > 7 || toCol < 0 || toCol > 7 || toRow < 0 || toRow > 7 || pawnCol < 0 || pawnCol > 7 || pawnRow < 0 || pawnRow > 7)
        return false;
    const int direction = whiteTurn ? -1 : 1;
    return board.squares[fromRow][fromCol] == (whiteTurn ? 1 : -1) && board.squares[toRow][toCol] == 0 && board.squares[pawnRow][pawnCol] == (whiteTurn ? -1 : 1) && fromRow == pawnRow && toRow == pawnRow + direction && toCol == pawnCol && std::abs(fromCol - toCol) == 1;
}
struct MoveState
{
    Board &board; bool &whiteTurn; bool &gameOver; std::string &gameOverMessage;
    std::string &enPassantPawnSquare; std::vector<std::string> &history;
    std::unordered_map<std::string, int> &positionCounts; int &halfmoveClock;
    NetLink &net; bool online; bool humanWhite;
};

bool finishMove(MoveState &state, const std::string &moveFrom, const std::string &moveTo, int promotionType)
{
        const int fromCol = moveFrom[0] - 'a';
        const int fromRow = '8' - moveFrom[1];
        const int toCol = moveTo[0] - 'a';
        const int toRow = '8' - moveTo[1];
        const int type = std::abs(state.board.squares[fromRow][fromCol]);
        const int homeRow = state.whiteTurn ? 7 : 0;
        const bool kingSideCastle = type == 6 && fromRow == homeRow && fromCol == 4 &&
                                    toRow == homeRow && toCol == 6;
        const bool queenSideCastle = type == 6 && fromRow == homeRow && fromCol == 4 &&
                                     toRow == homeRow && toCol == 2;
        const bool promotes = type == 1 && toRow == (state.whiteTurn ? 0 : 7);
        const bool moverWasWhite = state.whiteTurn;
        const bool enPassantCapture = isEnPassantMove(state.board, state.whiteTurn, state.enPassantPawnSquare, moveFrom, moveTo);
        const bool didCapture = std::abs(state.board.squares[toRow][toCol]) != 0 || enPassantCapture;
        const bool pawnDoubleStep = type == 1 && std::abs(toRow - fromRow) == 2;

        // Build standard algebraic notation before applying the move, while the
        // original state.board is available for capture and same-piece disambiguation.
        std::string notation;
        if (kingSideCastle)
            notation = "O-O";
        else if (queenSideCastle)
            notation = "O-O-O";
        else
        {
            static const char pieceLetters[] = {' ', ' ', 'R', 'N', 'B', 'Q', 'K'};
            // Add file/rank information only when another same-type piece can reach this square.
            if (type != 1)
                notation += pieceLetters[type];

            if (type != 1)
            {
                bool sameFile = false, sameRank = false, ambiguous = false;
                for (const Board::Move &candidate : state.board.getLegalMoves(state.whiteTurn))
                {
                    if (candidate.from == moveFrom || candidate.to != moveTo)
                        continue;
                    const int candidateRow = '8' - candidate.from[1];
                    const int candidateCol = candidate.from[0] - 'a';
                    if (std::abs(state.board.squares[candidateRow][candidateCol]) != type)
                        continue;
                    ambiguous = true;
                    sameFile = sameFile || candidate.from[0] == moveFrom[0];
                    sameRank = sameRank || candidate.from[1] == moveFrom[1];
                }
                if (ambiguous)
                {
                    if (!sameFile)
                        notation += moveFrom[0];
                    else if (!sameRank)
                        notation += moveFrom[1];
                    else
                        notation += moveFrom;
                }
            }
            if (didCapture)
            {
                if (type == 1)
                    notation += moveFrom[0];
                notation += 'x';
            }
            notation += moveTo;
            if (promotes)
                notation += "=" + std::string(1, pieceLetters[promotionType]);
        }

        // Leave state.history and turn state unchanged when the attempted move is illegal.
        if (!state.board.movePiece(moveFrom, moveTo, state.whiteTurn, promotionType))
            return false;

        state.enPassantPawnSquare = pawnDoubleStep ? moveTo : "";
        
        if (state.board.isCheckmate(!state.whiteTurn))
            notation += "#";
        else if (state.board.isKingChecked(!state.whiteTurn))
            notation += "+";
        state.history.push_back(notation);

        std::cout << state.history.size() << ". " << (moverWasWhite ? "White: " : "Black: ")
                  << state.history.back() << std::endl;
        // The local side sends its move; the other computer receives it over TCP.
        if (state.online && moverWasWhite == state.humanWhite)
            state.net.send(moveFrom + moveTo + std::to_string(promotionType));
        state.whiteTurn = !state.whiteTurn;

        const int repetitionCount = ++state.positionCounts[state.board.positionKey(state.whiteTurn)];

        if (didCapture || type == 1)
        {
            state.halfmoveClock  = 0;
        }
        else
        {
            ++state.halfmoveClock ;
        }    

        // The new side to move loses by checkmate, or draws by stalemate if it has no legal reply.
        if (state.board.isCheckmate(state.whiteTurn))
        {
            state.gameOver = true;
            state.gameOverMessage = state.whiteTurn ? "Black wins by checkmate!"
                                        : "White wins by checkmate!";
        }
        else if (state.board.isStalemate(state.whiteTurn))
        {
            state.gameOver = true;
            state.gameOverMessage = "Draw by stalemate!";
        }
        else if (state.board.isInsufficientMaterial())
        {
            state.gameOver = true;
            state.gameOverMessage = "Draw: insufficient material!";
        }
        else if (repetitionCount >= 5)
        {
            state.gameOver = true;
            state.gameOverMessage = "Draw by fivefold repetition!";
        }
        else if (state.halfmoveClock >= 100) // 50 moves by each player
        {
            state.gameOver = true;
            state.gameOverMessage = "Draw after 50-moves rule!";
        }
        return true;
}

// Initialize the window and run a selected chess game mode.
int main(int argc, char *argv[])
{
    const int SIZE = 120; // Pixel width and height of each board square.
    const int BOARD_SIZE = SIZE * 8;
    const int MOVE_PANEL_WIDTH = 300;
    Board board;
    RandomBot bot;
    bool gameStarted = false;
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

    NetLink net;
    const std::string mode = argc > 1 ? argv[1] : "";
    const bool hosting = mode == "host";
    const bool joining = mode == "join" && argc > 2;
    const bool online = hosting || joining;
    // Command-line host/join sessions skip the local mode menu.
    bool modeChosen = online;
    bool remoteRestart = false;
    if ((hosting && !net.host(5555)) || (joining && !net.join(argv[2], 5555)))
    {
        std::cout << "Could not start the network game." << std::endl;
        return 1;
    }
    if (online)
        humanWhite = hosting; // The host plays White.
    bool flipBoard = !humanWhite;

    // Create an 8-by-8 window and configure drawing resources.
    InitWindow(BOARD_SIZE + MOVE_PANEL_WIDTH, BOARD_SIZE, "Chess");
    SetTargetFPS(60);
    // Use one high-resolution font for labels and overlays, filtered for smaller drawing sizes.
    Font labelFont = LoadFontEx("C:/Windows/Fonts/arial.ttf", 64, nullptr, 0);
    GenTextureMipmaps(&labelFont.texture);
    SetTextureFilter(labelFont.texture, TEXTURE_FILTER_TRILINEAR);
    std::vector<std::string> history; // Successful moves, in the order they were played.
    std::unordered_map<std::string, int> positionCounts;
    int halfmoveClock = 0;
    MoveState moveState{board, whiteTurn, gameOver, gameOverMessage, enPassantPawnSquare, history, positionCounts, halfmoveClock, net, online, humanWhite};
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
    // Run the input and drawing loop until the user closes the window.
    while (!WindowShouldClose())
    {
        std::string message;
        // Poll once each frame so network input never stalls drawing or mouse input.
        if (online && net.poll(message))
        {
            if (message == "restart" && gameOver)
                remoteRestart = true;
            // A move looks like "e2e45". Check it before using it as array indexes.
            else if (!gameOver && whiteTurn != humanWhite && message.size() == 5 &&
                     message[0] >= 'a' && message[0] <= 'h' && message[1] >= '1' && message[1] <= '8' &&
                     message[2] >= 'a' && message[2] <= 'h' && message[3] >= '1' && message[3] <= '8' &&
                     message[4] >= '2' && message[4] <= '5')
                finishMove(moveState, message.substr(0, 2), message.substr(2, 2), message[4] - '0');
        }
        if (online && net.connected())
            gameStarted = true;
        if (online && net.lost())
        {
            gameOver = true;
            promotionPending = false;
            gameOverMessage = "Connection lost. Close and reopen.";
        }

        if (!online && gameStarted && playAgainstBot && !gameOver && !promotionPending && whiteTurn != humanWhite)
        {
            std::string botFrom, botTo;
            if (bot.chooseMove(board, whiteTurn, botFrom, botTo))
                finishMove(moveState, botFrom, botTo, 5);
        }

        // Convert the mouse position to a board row and column.
        int col = GetMouseX() / SIZE, row = GetMouseY() / SIZE;
        if (flipBoard)
        {
            col = 7 - col;
            row = 7 - row;
        }

        // Restart the game when the game-over button is clicked.
        const int restartButtonX = SIZE * 2;
        const int restartButtonY = SIZE * 3 + SIZE / 2;
        const int restartButtonWidth = SIZE * 4;
        const int restartButtonHeight = SIZE;
        const bool restartClicked = gameOver && !net.lost() &&
            IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
            GetMouseX() >= restartButtonX &&
            GetMouseX() < restartButtonX + restartButtonWidth &&
            GetMouseY() >= restartButtonY &&
            GetMouseY() < restartButtonY + restartButtonHeight;
        if (restartClicked && online)
            net.send("restart");
        if (restartClicked || remoteRestart)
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
            remoteRestart = false;
        }
        // A mode-selection click must not also be treated as a side-selection click.
        if (!online && !modeChosen && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            const int choiceY = SIZE * 3;
            if (GetMouseY() >= choiceY && GetMouseY() < choiceY + SIZE)
            {
                if (GetMouseX() >= SIZE && GetMouseX() < SIZE * 3)
                    modeChosen = true;
                else if (GetMouseX() >= SIZE * 5 && GetMouseX() < SIZE * 7)
                {
                    // Resolve the script beside the executable, independent of the launch directory.
                    const std::string hostScript = std::string(GetApplicationDirectory()) + "host.bat";
                    const std::string command = "start \"\" \"" + hostScript + "\"";
                    std::system(command.c_str());
                    break;
                }
            }
        }
        else if (!online && modeChosen && !gameStarted && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            const int choiceY = SIZE * 3;

            if (GetMouseY() >= choiceY && GetMouseY() < choiceY + SIZE)
            {
                if (GetMouseX() >= SIZE && GetMouseX() < SIZE * 3)
                {
                    humanWhite = true;
                    flipBoard = false;
                    gameStarted = true;
                }
                else if (GetMouseX() >= SIZE * 5 && GetMouseX() < SIZE * 7)
                {
                    humanWhite = false;
                    flipBoard = true;
                    gameStarted = true;
                }
            }
        }
        // Handle a left click only when it lands inside the board.
        if (gameStarted && (!online || whiteTurn == humanWhite) && !gameOver && !promotionPending && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
            GetMouseX() >= 0 && GetMouseX() < BOARD_SIZE &&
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
                refreshLegalMoves(board, whiteTurn, from, legalMoves);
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
                    finishMove(moveState, from, square, 5);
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
                else if (finishMove(moveState, promotionFrom, promotionTo, promotionType))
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

        display(board, textures, labelFont, SIZE, BOARD_SIZE, MOVE_PANEL_WIDTH,
                flipBoard, from, legalMoves, history, online, gameStarted,
                promotionPending, promotionInput, promotionError, gameOver,
                gameOverMessage, restartButtonY, modeChosen);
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
