"""Play your bot against Stockfish and estimate its Elo.

Usage:
  python match.py --bot ./bot_cli --stockfish /usr/games/stockfish \
                  --sf-elo 1400 --games 40 --sf-time 0.1

bot_cli is called as:  bot_cli startpos <moves so far...> [--depth N]
and must print ONE move in UCI notation (e.g. e2e4, e7e8q) to stdout.
Replaying the moves from the start position keeps castling and en passant exact.
"""
import argparse, math, random, subprocess, sys
import chess, chess.engine

def bot_move(bot_path, board, depth_args):
    moves = [m.uci() for m in board.move_stack]
    result = subprocess.run([bot_path, "startpos", *moves, *depth_args],
                            capture_output=True, text=True, timeout=300)
    if not result.stdout.strip():
        raise RuntimeError(f"bot gave no move (exit {result.returncode}): {result.stderr.strip()}")
    move = chess.Move.from_uci(result.stdout.split()[0])
    if move not in board.legal_moves:
        raise RuntimeError(f"bot played illegal move {out} in {board.fen()}")
    return move

def random_opening(plies=6):
    """A few random legal moves so games differ; both colours get the same one."""
    while True:
        b = chess.Board()
        for _ in range(plies):
            b.push(random.choice(list(b.legal_moves)))
            if b.is_game_over():
                break
        if not b.is_game_over():
            return b

def play_game(bot_path, depth_args, engine, sf_limit, opening, bot_is_white, max_plies=300):
    board = opening.copy()
    while not board.is_game_over(claim_draw=True) and board.ply() < max_plies:
        bots_turn = (board.turn == chess.WHITE) == bot_is_white
        move = bot_move(bot_path, board, depth_args) if bots_turn \
            else engine.play(board, sf_limit).move
        board.push(move)
    if board.is_checkmate():
        bot_won = (board.turn == chess.WHITE) != bot_is_white
        return 1.0 if bot_won else 0.0
    return 0.5   # draw, claimed draw, or move cap

def elo_from_score(score):
    score = min(max(score, 0.01), 0.99)
    return -400 * math.log10(1 / score - 1)

def main():
    p = argparse.ArgumentParser()
    p.add_argument("--bot", required=True)
    p.add_argument("--depth", type=int, default=7)
    p.add_argument("--stockfish", required=True)
    p.add_argument("--sf-elo", type=int, default=2000)   # SF accepts 1320..3190
    p.add_argument("--sf-time", type=float, default=0.1)
    p.add_argument("--games", type=int, default=501)      # played in colour-swapped pairs
    a = p.parse_args()

    engine = chess.engine.SimpleEngine.popen_uci(a.stockfish)
    engine.configure({"UCI_LimitStrength": True, "UCI_Elo": a.sf_elo})
    limit = chess.engine.Limit(time=a.sf_time)
    

    total = 0.0; n = 0; w = d = l = 0
    white_w = white_d = white_l = 0
    black_w = black_d = black_l = 0
    for _ in range(a.games // 2):
        opening = random_opening()
        for bot_is_white in (True, False):     # same opening, colours swapped
            r = play_game(a.bot, ["--depth", str(a.depth)], engine, limit, opening, bot_is_white)
            total += r; n += 1
            w += r == 1; d += r == 0.5; l += r == 0
            if bot_is_white:
                white_w += r == 1; white_d += r == 0.5; white_l += r == 0
            else:
                black_w += r == 1; black_d += r == 0.5; black_l += r == 0
            print(
                    f"Game {n}/{a.games} | "
                    f"Depth: {a.depth} | "
                    f"Result: {'WIN' if r == 1 else 'DRAW' if r == 0.5 else 'LOSS'} | "
                    f"Score: {total/n:.3f} | "
                    f"W: {w} D: {d} L: {l}",
                    flush=True
        )

    score = total / n
    white_games = white_w + white_d + white_l
    black_games = black_w + black_d + black_l

    white_score = (white_w + 0.5 * white_d) / white_games
    black_score = (black_w + 0.5 * black_d) / black_games

    print("\n--- PERFORMANCE BY COLOR ---")

    print(f"WHITE:")
    print(f"  Wins: {white_w} | Draws: {white_d} | Losses: {white_l}")
    print(f"  Win rate: {white_w / white_games * 100:.1f}%")
    print(f"  Score: {white_score * 100:.1f}%")

    print(f"BLACK:")
    print(f"  Wins: {black_w} | Draws: {black_d} | Losses: {black_l}")
    print(f"  Win rate: {black_w / black_games * 100:.1f}%")
    print(f"  Score: {black_score * 100:.1f}%")
    print(f"\n+{w} ={d} -{l}  score {score:.3f}")
    print(f"\n{'=' * 45}")
    print(f"FINAL RESULTS ({n} GAMES)")
    print(f"{'=' * 45}")
    print(f"Wins: {w} | Draws: {d} | Losses: {l}")
    print(f"Score: {score:.3f} ({score * 100:.1f}%)")
    print(f"Opponent: Stockfish {a.sf_elo}")
    print(f"Bot depth: {a.depth}")
    print(f"Estimated Elo: {a.sf_elo + elo_from_score(score):.0f}")
    print(f"Sample size: {n} games")
    print(
        "Reliability: Preliminary estimate"
        if n < 100
        else "Reliability: Better estimate, but still subject to statistical variation"
        if n < 500
        else "Reliability: Larger sample, more confidence in the estimate"
    )
    engine.quit()
if __name__ == "__main__":
    main()