"""Run the course judge and Botzone bot as single-request processes."""

import argparse
import json
import math
import subprocess
import sys
import tempfile
import time
from pathlib import Path


def require(condition, message):
    if not condition:
        raise ValueError(message)


def exchange(program, request, timeout):
    payload = json.dumps(request, separators=(",", ":")) + "\n"
    start = time.perf_counter()
    run = subprocess.run([program], input=payload, capture_output=True, text=True,
                         timeout=timeout)
    elapsed_ms = (time.perf_counter() - start) * 1000
    require(run.returncode == 0, f"{program.name} exited {run.returncode}: {run.stderr.strip()}")
    lines = run.stdout.splitlines()
    require(len(lines) == 1, f"{program.name}: expected one JSON line, got {run.stdout!r}")
    reply = json.loads(lines[0])
    require(isinstance(reply, dict), f"{program.name}: expected a JSON object")
    return reply, elapsed_ms


def save(path, record):
    # The judge uses getline. Keep the log on one line for direct stdin replay.
    path.write_text(json.dumps(record, separators=(",", ":")) + "\n", encoding="utf-8")


def play(judge, bot, timeout, path):
    record = {"log": [], "dice": [], "move_ms": []}
    log = record["log"]
    try:
        while True:
            output, _ = exchange(judge, {"log": log}, timeout)
            record["result"] = output
            if output["command"] == "finish":
                display = output["display"]
                require("err" not in display, f"judge verdict: {display.get('err')}")
                require(display["winner"] in (0, 1), f"unexpected result: {display}")
                require(record["dice"] and display["turn"] == len(record["dice"]) - 1,
                        "terminal turn does not match the recorded moves")
                return display["winner"], record["move_ms"]

            require(output["command"] == "request", f"unexpected judge command: {output}")
            opening = not log
            # Each move decreases the total remaining row/column distance to the goals.
            # On the initial board that total is 40 per side. Captures only reduce it.
            require(len(record["dice"]) < 80, "judge requested more than 80 moves")
            content = output["content"]
            expected = {"0", "1"} if opening else {str(len(record["dice"]) % 2)}
            require(set(content) == expected, f"unexpected players: {list(content)}")
            answers = {}
            for key, request in content.items():
                phase = "layout" if opening else "move"
                require(request["phase"] == phase and request["color"] == int(key),
                        f"unexpected request for player {key}: {request}")
                if not opening:
                    record["dice"].append(request["dice"])
                turn_timeout = timeout * 2 if opening else timeout
                reply, elapsed = exchange(bot, request, turn_timeout)
                answers[key] = {"response": reply}
                if not opening:
                    record["move_ms"].append(elapsed)
            log.extend([{"output": output}, answers])
    except (OSError, ValueError, KeyError, TypeError, subprocess.TimeoutExpired) as exc:
        record["error"] = str(exc)
        raise
    finally:
        save(path, record)


def batch(judge, bot, args):
    parent = args.build_dir / "matches"
    parent.mkdir(parents=True, exist_ok=True)
    directory = Path(tempfile.mkdtemp(prefix="run-", dir=parent))
    print(f"Logs: {directory}", flush=True)
    times = []
    wins = [0, 0]
    for game in range(1, args.games + 1):
        path = directory / f"game-{game:03d}.json"
        print(f"[{game}/{args.games}] {path.name}", flush=True)
        winner, moves = play(judge, bot, args.timeout, path)
        wins[winner] += 1
        times.extend(moves)
    times.sort()
    summary = {"games": args.games, "red_wins": wins[0], "blue_wins": wins[1],
               "moves": len(times), "timeout_s": args.timeout,
               "first_turn_timeout_s": args.timeout * 2}
    for label, fraction in (("p95_ms", 0.95), ("p99_ms", 0.99), ("max_ms", 1)):
        summary[label] = round(times[math.ceil(fraction * len(times)) - 1], 2)
    save(directory / "summary.json", summary)
    print(json.dumps(summary))


def check_cases(judge, bot, timeout):
    def judge_log(log):
        return exchange(judge, {"log": log}, timeout)[0]

    opening = judge_log([])
    require(opening["command"] == "request" and set(opening["content"]) == {"0", "1"},
            "expected simultaneous layout requests")

    def layouts(red, blue):
        log = [{"output": opening}, {"0": {"response": red}, "1": {"response": blue}}]
        return log, judge_log(log)

    def verdict(output, winner, error):
        display = output["display"]
        require(output["command"] == "finish" and display.get("err") == error
                and display.get("winner") == winner, f"wrong verdict: {output}")

    ascending = {"layout": [1, 2, 3, 4, 5, 6]}
    descending = {"layout": [6, 5, 4, 3, 2, 1]}
    for red_code, blue_code, red_layout, blue_layout in (
        (0, 719, ascending, descending), (719, 0, descending, ascending)
    ):
        _, codes = layouts({"code": red_code}, {"code": blue_code})
        _, arrays = layouts(red_layout, blue_layout)
        require(codes["command"] == arrays["command"] == "request", "valid layouts rejected")
        require(codes["content"]["0"]["board"] == arrays["content"]["0"]["board"],
                "layout code and permutation produced different boards")
        for key, layout in (("red_layout", red_layout), ("blue_layout", blue_layout)):
            require(codes["display"][key] == layout["layout"], f"incorrect {key}")
    duplicate = {"layout": [1, 1, 3, 4, 5, 6]}
    out_of_range = {"layout": [1, 2, 3, 4, 5, 7]}
    verdict(layouts(duplicate, ascending)[1], 1, "INVALIDLAYOUT")
    verdict(layouts(ascending, out_of_range)[1], 0, "INVALIDLAYOUT")
    verdict(layouts(duplicate, out_of_range)[1], 2, "INVALIDLAYOUT")

    def move(r0, c0, r1, c1):
        return {"x0": r0, "y0": c0, "x1": r1, "y1": c1}

    def turn(log, output, player, dice, reply=None):
        # Replay reads the die from the preceding judge frame. Leave its board intact.
        require(output["command"] == "request" and set(output["content"]) == {player},
                f"expected a turn for player {player}: {output}")
        request = output["content"][player]
        request["dice"] = dice
        if reply is None:
            reply, _ = exchange(bot, request, timeout)
        log = log + [{"output": output}, {player: {"response": reply}}]
        return log, judge_log(log), reply

    start, first = layouts(ascending, ascending)
    _, after, red_move = turn(start, first, "0", 2)
    require(after["command"] == "request" and (red_move["x0"], red_move["y0"]) == (0, 1),
            f"red opening roll 2 must move R2 legally: {red_move}")
    for reply, error in (("not JSON", "INVALID_INPUT"),
                         (move(0, 1, 0, 5), "INVALIDMOVE"),
                         (move(0, 1, 0, 0), "INVALIDMOVE")):
        verdict(turn(start, first, "0", 2, reply)[1], 1, error)

    # Blue captures B5, B4, then B2. Red advances along the top and right edges.
    log, output = start, first
    for player, die, step in (
        ("0", 2, (0, 1, 0, 2)), ("1", 2, (4, 3, 3, 3)),
        ("0", 2, (0, 2, 0, 3)), ("1", 1, (4, 4, 3, 4)),
        ("0", 2, (0, 3, 0, 4)), ("1", 1, (3, 4, 3, 3)),
        ("0", 2, (0, 4, 1, 4)),
    ):
        log, output, _ = turn(log, output, player, die, move(*step))
    board = output["content"]["1"]["board"]
    require(sorted(-cell for row in board for cell in row if cell < 0) == [1, 3, 6],
            "expected B1, B3, B6 before the split roll")
    _, after, blue_move = turn(log, output, "1", 4)
    require(after["command"] == "request" and
            board[blue_move["x0"]][blue_move["y0"]] in (-3, -6),
            f"blue roll 4 must move B3 or B6 legally: {blue_move}")
    print("Passed layout compatibility, fixed red/blue dice, and invalid verdict cases.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=Path("build/bot"))
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--games", type=int, default=1, help="number of self-play games")
    mode.add_argument("--check", action="store_true", help="run deterministic judge cases")
    parser.add_argument("--timeout", type=float, default=1.0,
                        help="seconds per normal turn (first turn gets 2x)")
    args = parser.parse_args()
    if args.games < 1 or not math.isfinite(args.timeout) or args.timeout <= 0:
        parser.error("game count and timeout must be positive and finite")
    judge = (args.build_dir / "judger").resolve()
    bot = (args.build_dir / "einstein_botzone").resolve()
    if args.check:
        check_cases(judge, bot, args.timeout)
    else:
        batch(judge, bot, args)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, TypeError, subprocess.TimeoutExpired) as error:
        sys.exit(str(error))
