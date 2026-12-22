"""Compare two UCI-style bot_cli executables in paired, color-swapped games.

Usage:
  python match_bots.py --old-bot ./bot_cli.exe --new-bot ./bot_cli_new.exe \
      --games 40 --depth 5

Both executables must accept the bot_cli interface:
  bot_cli startpos <moves so far...> --depth N
"""
import argparse
import math
import random
import subprocess
from pathlib import Path

import chess


def resolve_bot(path):
    candidate = Path(path).expanduser()
    return str(candidate.resolve()) if candidate.exists() else path


def bot_move(bot_path, board, depth):
    moves = [move.uci() for move in board.move_stack]
    command = [bot_path, "startpos", *moves, "--depth", str(depth)]
    try:
        result = subprocess.run(
            command,
            capture_output=True,
            text=True,
            timeout=300,
            check=False,
        )
    except subprocess.TimeoutExpired as exc:
        raise RuntimeError(f"bot timed out on {board.fen()}: {bot_path}") from exc

    output = result.stdout.strip()
    if result.returncode != 0 or not output:
        raise RuntimeError(
            f"bot failed on {board.fen()} (exit {result.returncode}): "
            f"{result.stderr.strip() or output or 'no output'}"
        )

    try:
        move = chess.Move.from_uci(output.split()[0])
    except ValueError as exc:
        raise RuntimeError(f"bot returned invalid UCI move {output!r}") from exc

    if move not in board.legal_moves:
        raise RuntimeError(f"bot returned illegal move {move.uci()} on {board.fen()}")
    return move


def random_opening(plies, rng):
    board = chess.Board()
    for _ in range(plies):
        if board.is_game_over(claim_draw=True):
            break
        board.push(rng.choice(list(board.legal_moves)))
    return board


def play_game(old_bot, new_bot, depth, opening, new_is_white, max_plies):
    board = opening.copy()

    while not board.is_game_over(claim_draw=True) and board.ply() < max_plies:
        new_to_move = (board.turn == chess.WHITE) == new_is_white
        bot = new_bot if new_to_move else old_bot
        board.push(bot_move(bot, board, depth))

    if board.ply() >= max_plies and not board.is_game_over(claim_draw=True):
        return 0.5, board.ply(), "move cap"

    outcome = board.outcome(claim_draw=True)
    if outcome is None or outcome.winner is None:
        return 0.5, board.ply(), "draw"
    new_won = outcome.winner == new_is_white
    return (1.0 if new_won else 0.0), board.ply(), "new win" if new_won else "old win"


def elo_from_score(score):
    score = min(max(score, 0.01), 0.99)
    return 400 * math.log10(score / (1 - score))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--old-bot", required=True, help="path to the old bot_cli executable")
    parser.add_argument("--new-bot", required=True, help="path to the new bot_cli executable")
    parser.add_argument("--games", type=int, default=40, help="even number of games (default: 40)")
    parser.add_argument("--depth", type=int, default=5, help="search depth for both bots (default: 5)")
    parser.add_argument("--opening-plies", type=int, default=6, help="random opening length (default: 6)")
    parser.add_argument("--max-plies", type=int, default=300, help="move cap per game (default: 300)")
    parser.add_argument("--seed", type=int, default=None, help="seed for repeatable openings")
    args = parser.parse_args()

    if args.games < 2 or args.games % 2:
        parser.error("--games must be an even number of at least 2")
    if args.depth < 1 or args.opening_plies < 0 or args.max_plies < 1:
        parser.error("depth and max plies must be positive; opening plies cannot be negative")

    old_bot = resolve_bot(args.old_bot)
    new_bot = resolve_bot(args.new_bot)
    rng = random.Random(args.seed)

    new_wins = draws = old_wins = 0
    color_scores = {True: [], False: []}  # keyed by whether New plays White
    game_number = 0

    for _ in range(args.games // 2):
        opening = random_opening(args.opening_plies, rng)
        for new_is_white in (True, False):
            game_number += 1
            score, plies, result = play_game(
                old_bot, new_bot, args.depth, opening, new_is_white, args.max_plies
            )
            color_scores[new_is_white].append(score)
            if score == 1.0:
                new_wins += 1
            elif score == 0.0:
                old_wins += 1
            else:
                draws += 1

            new_color = "White" if new_is_white else "Black"
            print(
                f"Game {game_number}/{args.games} | New: {new_color} | "
                f"Result: {result} | Plies: {plies} | "
                f"New score: {(new_wins + 0.5 * draws) / game_number:.3f}",
                flush=True,
            )

    new_score = (new_wins + 0.5 * draws) / args.games
    print("\n--- RESULTS ---")
    print(f"New wins: {new_wins} | Draws: {draws} | Old wins: {old_wins}")
    print(f"New score: {new_score:.3f}")
    print(f"Estimated Elo difference (New - Old): {elo_from_score(new_score):+.0f}")
    for new_is_white, label in ((True, "New as White"), (False, "New as Black")):
        scores = color_scores[new_is_white]
        print(f"{label}: {(sum(scores) / len(scores)):.3f} score")


if __name__ == "__main__":
    main()
