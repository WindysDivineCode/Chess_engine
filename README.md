# Chess Project

A small C++ chess application with a raylib graphical interface, a move-validating board model, and a depth-limited minimax bot. The repository also includes a command-line bot interface and a Python script for playing bot-versus-Stockfish matches.

For a ready-to-run Windows download, get the [latest release](https://github.com/WindysDivineCode/Chess_engine/releases/latest), extract the full ZIP, and run chess.exe from the extracted folder.

## Repository layout

- `main.cpp` — raylib game window, mouse and keyboard input, move history, and game flow.
- `Board.h` / `Board.cpp` — board state, legal move generation, FEN loading, special moves, position hashes, and draw/check detection.
- `Piece.h` / `Piece.cpp` — piece types and their movement patterns.
- `Bot.h` / `Bot.cpp` — minimax search, alpha-beta pruning, move ordering, and position evaluation.
- `bot_cli.cpp` — command-line wrapper that reads a position and prints one UCI move.
- `match.py` — runs games against a UCI-compatible Stockfish executable and reports an approximate Elo estimate.
- `pieces/` — image assets used by the GUI.
- `stockfish/` — bundled Stockfish source, documentation, and a Windows executable. See `stockfish/README.md` for Stockfish-specific instructions and licensing.

## Build and launch

The GUI source depends on raylib. Build `main.cpp`, `Board.cpp`, `Piece.cpp`, and `Bot.cpp` together, linking against raylib and its platform dependencies. The checked-in `chess.exe` is a prebuilt Windows executable; run it from the project directory so it can find the `pieces/` assets. The GUI also loads `C:/Windows/Fonts/arial.ttf`, so that font path must exist or be adjusted for other systems.

The repository does not currently include a root build configuration. Use the compiler and raylib setup appropriate for your platform, or use the included executable on Windows.

## Playing

At startup, choose **White**, **Black**, or **Self Play**. Select a piece and then one of its highlighted legal destinations. For castling, select the king and click the matching corner rook. When a pawn reaches the last rank, type `Q`, `R`, `B`, or `N` (the interface also accepts the full piece name), then press Enter. Backspace edits the choice; Delete cancels promotion. Use the Restart button after a game ends.

The GUI bot is configured in `main.cpp` with `MinimaxBot bot(9)`. The number is the search depth in plies; increasing it can make the bot take substantially longer to move.

## Command-line bot

`bot_cli` accepts either a FEN position or `startpos`, followed by zero or more UCI moves. It prints one move in UCI notation and exits:

```text
bot_cli startpos e2e4 e7e5 --depth 7
bot_cli "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -" --depth 7
```

Depth defaults to 4. Promotion moves are printed with a suffix such as `e7e8q`. A malformed FEN or illegal supplied move is reported on standard error and returns a nonzero exit code. The CLI currently reports queen promotion for its own selected move.

## Match script

`match.py` requires Python, `python-chess`, a built `bot_cli`, and a Stockfish executable that supports UCI. Example:

```text
python match.py --bot ./bot_cli --stockfish ./stockfish/stockfish-windows-x86-64-universal.exe --sf-elo 1400 --games 40 --sf-time 0.1 --depth 4
```

Options include bot search depth, Stockfish target Elo and move time, and game count. Games are played in colour-swapped pairs from the same randomized opening. The reported Elo is a rough estimate for the selected Stockfish settings and sample; results vary with openings, time control, and game count. `python-chess` can be installed with `python -m pip install python-chess`.

## Board and move conventions

`Board::squares[row][column]` uses row 0 for rank 8 and column 0 for file a. Empty squares are 0; piece values are pawn 1, rook 2, knight 3, bishop 4, queen 5, and king 6. White pieces use positive values and black pieces negative values. Public move endpoints use algebraic squares such as `e2` and `e4`; CLI moves use UCI coordinate notation such as `e2e4`.

## Downloading and running from a fresh checkout

Clone the repository and keep the executable and assets together:

```text
git clone https://github.com/WindysDivineCode/Chess_engine.git
cd Chess_engine
```

On Windows, run `chess.exe` from this directory. The GUI loads its piece images using paths under `pieces/`, so moving the executable without that directory will prevent the images from loading. The GUI also requests the Arial font from `C:/Windows/Fonts/arial.ttf`. If the window fails to start because a runtime DLL is missing, install or provide the matching raylib and MinGW runtime libraries for that executable; this repository does not currently have a dedicated installer or package setup.

The repository has no root CMake, Make, or IDE project file. To build from source, install a C++17-compatible compiler and raylib development files, then compile `main.cpp`, `Board.cpp`, `Piece.cpp`, and `Bot.cpp` and link raylib plus the platform's windowing libraries. For example, on a raylib-enabled MinGW setup, the command has this form:

```text
g++ -std=c++17 -O2 main.cpp Board.cpp Piece.cpp Bot.cpp -o chess.exe -lraylib -lopengl32 -lgdi32 -lwinmm
```

Exact raylib linker flags and runtime DLL requirements depend on how raylib and the compiler were installed. To build the command-line bot, which does not use raylib, compile `bot_cli.cpp`, `Board.cpp`, `Piece.cpp`, and `Bot.cpp` together:

```text
g++ -std=c++17 -O2 bot_cli.cpp Board.cpp Piece.cpp Bot.cpp -o bot_cli.exe
```

Run commands from the repository root unless you adjust the asset paths. The `stockfish/` directory is a separate upstream project; its own build and usage instructions are in `stockfish/README.md` and `stockfish/wiki/`.

## Optional bot-versus-Stockfish setup

Install Python 3 and the match script dependency, then run `match.py` with paths to the bot and Stockfish executables. On Windows, use executable names such as `bot_cli.exe` and `stockfish/stockfish-windows-x86-64-universal.exe`; quote paths if they contain spaces. The script starts both programs as subprocesses, so they must be runnable on the machine. The included Stockfish binary is built for compatible 64-bit Windows systems; use a Stockfish build for your platform otherwise.

