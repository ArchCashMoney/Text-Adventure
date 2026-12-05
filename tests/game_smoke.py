#!/usr/bin/env python3
"""Exercise the compiled game through its public command-line interface.

Usage: python3 tests/game_smoke.py ./build/dungeon
No third-party Python packages are required.
"""

import json
import re
import subprocess
import sys
from collections import deque
from pathlib import Path


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def run_game(executable, arguments, commands="", expected_code=0):
    result = subprocess.run(
        [str(executable), *arguments],
        input=commands,
        text=True,
        capture_output=True,
        timeout=15,
        check=False,
    )
    require(
        result.returncode == expected_code,
        f"{arguments}: exit {result.returncode}, expected {expected_code}\n"
        f"{result.stdout}\n{result.stderr}",
    )
    return result


def route(rooms, start, target, allow_locked):
    pending = deque([start])
    previous = {start: None}
    while pending:
        current = pending.popleft()
        if current == target:
            steps = []
            while previous[current] is not None:
                parent, direction = previous[current]
                steps.append((direction, current))
                current = parent
            return list(reversed(steps))
        for direction, destination in rooms[current]["exits"].items():
            if destination in previous:
                continue
            if rooms[destination]["locked"] and not allow_locked:
                continue
            previous[destination] = (current, direction)
            pending.append(destination)
    raise RuntimeError(f"No route from {start} to {target}")


def generated_win(executable, width, height, seed):
    options = ["--width", str(width), "--height", str(height), "--seed", str(seed)]
    inspected = run_game(executable, [*options, "--inspect"])
    graph = json.loads(inspected.stdout)
    require(graph["seed"] == seed, "Inspection returned the wrong seed")
    rooms = {room["name"]: room for room in graph["rooms"]}
    require(len(rooms) == width * height + 2, "Inspection returned the wrong room count")
    key_rooms = [name for name, room in rooms.items() if "iron key" in room["items"]]
    require(len(key_rooms) == 1, "Expected one key room")
    key_room = key_rooms[0]
    commands = ["take iron sword", "take health potion"]
    to_key = route(rooms, graph["start"], key_room, allow_locked=False)
    to_exit = route(rooms, key_room, graph["exit"], allow_locked=True)
    for direction, _ in to_key:
        # The pursuing goblin can arrive after any successful move. Attacking
        # an empty room is free, so this also covers every possible arrival.
        commands.extend(["attack"] * 4)
        commands.append(f"go {direction}")
    commands.extend(["attack"] * 4)
    commands.append("take iron key")
    for direction, _ in to_exit:
        commands.extend(["attack"] * 4)
        commands.append(f"go {direction}")
    result = run_game(executable, options, "\n".join(commands) + "\n")
    require("YOU WIN" in result.stdout, f"Generated playthrough failed: {options}\n{result.stdout}")
    require("You have been slain" not in result.stdout, "Winning playthrough killed player")


def pursuit_and_undo(executable):
    # Standard libraries may implement seeded distribution sampling differently.
    # Select a sufficiently distant enemy from the actual inspected graph.
    for seed in [42, *range(32)]:
        options = ["--width", "8", "--height", "8", "--seed", str(seed)]
        graph = json.loads(run_game(executable, [*options, "--inspect"]).stdout)
        rooms = {room["name"]: room for room in graph["rooms"]}
        goblin = next(name for name, room in rooms.items() if room["enemy"] == "Goblin")
        approach = route(rooms, graph["start"], goblin, allow_locked=False)
        distance = len(approach)
        if distance >= 3:
            break
    else:
        raise RuntimeError("No pursuit fixture had at least three initial steps")
    setup = ["take iron sword", "take health potion", "look", "inventory", "stats",
             "go up", "dance", "undo"]
    # Restarting the same seed lets us verify the exact arrival boundary without
    # requiring a private state hook or assuming every maze has the same shape.
    before = run_game(
        executable, options,
        "\n".join(setup + ["wait"] * (distance - 1) + ["look", "quit"]) + "\n",
    ).stdout
    require("Goblin follows you" not in before and "[!] Goblin is here!" not in before,
            "Goblin arrived early: a free or invalid command advanced pursuit")
    waiting = []
    for _ in range(distance):
        waiting.extend(["wait", "look", "inventory", "stats", "go up"])
    arrived = run_game(
        executable, options, "\n".join(setup + waiting + ["look", "stats", "quit"]) + "\n",
    ).stdout
    require(arrived.count("Goblin follows you") == 1, "Goblin did not arrive at its BFS distance")
    require("[!] Goblin is here!" in arrived, "Arriving goblin is not visible in the room")
    require("hits you" not in arrived, "Pursuit caused an automatic combat hit")
    require(set(re.findall(r"HP:\s+(\d+) / 100", arrived)) == {"100"},
            "Waiting or invalid actions changed player health")

    first_direction = approach[0][0]
    reverse = {"north": "south", "south": "north", "east": "west", "west": "east"}
    # One player step toward the Goblin and its immediate pursuing step reduce
    # the remaining separation by two. Wait for the rest, then exercise the
    # movement and undo guards before and during combat.
    commands = ["take iron sword", "take health potion", f"go {first_direction}"]
    commands.extend(["wait"] * (distance - 2))
    commands.extend([
        "undo", f"go {reverse[first_direction]}", "attack", "undo", "stats",
        "attack", "undo", "use health potion", "stats", "quit",
    ])
    combat = run_game(executable, options, "\n".join(commands) + "\n").stdout
    require(combat.count("blocks your way!") == 3,
            "Live enemy did not block movement and both undo attempts")
    require(combat.count("The Goblin hits you for 8 damage!") == 1,
            "Sword combat did not apply exactly one Goblin counterattack")
    require("The Goblin collapses!" in combat, "Two sword attacks did not defeat the Goblin")
    require(f"You backtrack to {graph['start']}." in combat,
            "Blocked undo consumed history or undo remained blocked after combat")
    require("You drink the health potion. HP: 92 -> 100." in combat,
            "Potion did not restore and cap health after combat")


def main():
    require(len(sys.argv) == 2, "Usage: python3 tests/game_smoke.py PATH_TO_DUNGEON")
    executable = Path(sys.argv[1]).resolve()
    require(executable.is_file(), f"Executable not found: {executable}")

    invalid_options = [
        ["--seed"], ["--width"], ["--height"], ["--unknown"],
        ["--seed", "-1"], ["--seed", "4294967296"], ["--seed", "abc"],
        ["--seed", "1extra"], ["--width", "1"], ["--width", "41"],
        ["--width", "2extra"], ["--height", "0"], ["--height", "41"],
        ["--height", "2extra"], ["--classic", "--inspect"],
    ]
    for options in invalid_options:
        result = run_game(executable, options, expected_code=2)
        require(bool(result.stderr.strip()), f"Invalid arguments lack an explanation: {options}")

    help_text = run_game(executable, ["--help"]).stdout
    require("--seed" in help_text and "--classic" in help_text, "CLI help omits key options")
    first = run_game(executable, ["--seed", "123456"], "quit\n").stdout
    second = run_game(executable, ["--seed", "123456"], "quit\n").stdout
    require(first == second, "Seeded command-line output is not reproducible")

    classic_commands = [
        "go east", "go north", "take iron sword", "take health potion",
        "attack", "attack", "go south", "go south", "take iron key",
        "go north", "go east", "go east", "attack", "attack", "attack",
        "attack", "go north",
    ]
    classic = run_game(executable, ["--classic"], "\n".join(classic_commands) + "\n")
    require("YOU WIN" in classic.stdout, f"Classic dungeon regression failed\n{classic.stdout}")
    pursuit_and_undo(executable)

    cases = [(2, 2, seed) for seed in range(8)]
    cases += [(5, 4, seed) for seed in range(8)]
    cases += [(8, 8, seed) for seed in (0, 7, 42, 4294967295)]
    cases += [(40, 40, 42)]
    for width, height, seed in cases:
        generated_win(executable, width, height, seed)
    print(
        f"PASS: {len(cases)} generated winning playthroughs, classic win, "
        f"{len(invalid_options)} CLI errors, pursuit timing, combat/undo guards, "
        "healing, help, and reproducibility."
    )


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, ValueError, KeyError, subprocess.TimeoutExpired) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        sys.exit(1)
