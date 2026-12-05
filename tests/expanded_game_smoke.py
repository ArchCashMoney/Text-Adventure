#!/usr/bin/env python3
"""Black-box expanded gameplay checks; only Python's standard library is used.

Usage: python3 tests/expanded_game_smoke.py PATH_TO_DUNGEON
Subprocess working directories live in temporary folders; no game files are written.
"""

import heapq
import json
import os
import re
import selectors
import subprocess
import sys
import tempfile
import time
from collections import deque
from pathlib import Path

DIRECTIONS = ("north", "east", "south", "west", "up", "down")


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def run_game(executable, arguments, commands="", expected_code=0, cwd=None):
    result = subprocess.run(
        [str(executable), *arguments], input=commands, text=True,
        capture_output=True, timeout=20, check=False, cwd=cwd,
    )
    require(result.returncode == expected_code,
            f"Arguments {arguments}: exit {result.returncode}, expected {expected_code}\n"
            f"{result.stdout[-3000:]}\n{result.stderr}")
    return result


def inspect(executable, options):
    graph = json.loads(run_game(executable, [*options, "--inspect"]).stdout)
    rooms = {room["name"]: room for room in graph["rooms"]}
    require(len(rooms) == len(graph["rooms"]), "Inspection has duplicate room names")
    for room in rooms.values():
        require(all(field in room for field in (
            "floor", "terrain_cost", "required_key", "enemy_behavior", "camp", "rested"
        )), "Inspection omits expanded room state")
    return graph, rooms


def route(rooms, start, target, allow_locked=False, floor=None):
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
        for direction in DIRECTIONS:
            destination = rooms[current]["exits"].get(direction)
            if destination is None or destination in previous:
                continue
            if floor is not None and rooms[destination]["floor"] != floor:
                continue
            if not allow_locked and rooms[destination]["locked"]:
                continue
            previous[destination] = (current, direction)
            pending.append(destination)
    raise RuntimeError(f"No route from {start} to {target}")


def minimum_cost(rooms, start, target):
    frontier = [(0, start)]
    distances = {start: 0}
    while frontier:
        cost, current = heapq.heappop(frontier)
        if cost != distances[current]:
            continue
        if current == target:
            return cost
        for destination in rooms[current]["exits"].values():
            candidate = cost + rooms[destination]["terrain_cost"]
            if candidate < distances.get(destination, float("inf")):
                distances[destination] = candidate
                heapq.heappush(frontier, (candidate, destination))
    raise RuntimeError("Independent weighted search could not reach exit")


class Session:
    """Read a real CLI prompt before sending each action; no private game hooks."""

    def __init__(self, executable, options, cwd):
        self.process = subprocess.Popen(
            [str(executable), *options], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, cwd=cwd, bufsize=0,
        )
        self.selector = selectors.DefaultSelector()
        self.selector.register(self.process.stdout, selectors.EVENT_READ)
        self.current = None
        self.outputs = []
        self.initial = self._read()

    def _read(self):
        chunks = bytearray()
        deadline = time.monotonic() + 15
        while True:
            require(time.monotonic() < deadline,
                    "Timed out waiting for CLI prompt\n" + bytes(chunks).decode(errors="replace"))
            events = self.selector.select(timeout=0.1)
            if not events:
                if self.process.poll() is not None:
                    break
                continue
            data = os.read(self.process.stdout.fileno(), 65536)
            if not data:
                self.process.wait(timeout=5)
                break
            chunks.extend(data)
            if chunks.endswith(b"\n> "):
                break
        output = chunks.decode("utf-8", errors="replace")
        locations = re.findall(r"^=== (.+) ===$", output, re.MULTILINE)
        if locations:
            self.current = locations[-1]
        self.outputs.append(output)
        require("You have been slain" not in output,
                "Adaptive winning strategy died\n" + "".join(self.outputs[-12:]))
        return output

    def command(self, command):
        require(self.process.poll() is None,
                "Command sent to a finished game: " + command + "\n" + "".join(self.outputs[-8:]))
        self.process.stdin.write((command + "\n").encode("utf-8"))
        self.process.stdin.flush()
        return self._read()

    def stats(self):
        output = self.command("stats")
        result = {}
        for key, pattern in {
            "hp": r"HP:\s+(\d+) / 100", "attack": r"Attack:\s+(\d+)",
            "armor": r"Armor:\s+(\d+)", "floor": r"Floor:\s+(\d+)",
            "turn": r"Movement turns:\s+(\d+)",
        }.items():
            match = re.search(pattern, output)
            require(match is not None, f"Missing {key} in stats: {output}")
            result[key] = int(match.group(1))
        result["pathfinding"] = re.search(r"Pathfinding:\s+(\w+)", output).group(1)
        return result

    def inventory(self):
        return re.findall(r"^  - (.+)$", self.command("inventory"), re.MULTILINE)

    def close(self):
        if self.process.poll() is None:
            try:
                self.command("quit")
            except (BrokenPipeError, RuntimeError):
                self.process.terminate()
        try:
            self.process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait(timeout=5)
        self.selector.close()
        self.process.stdin.close()
        self.process.stdout.close()

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()


def collect_items(session):
    output = session.command("look")
    if "Items here:\n" not in output:
        return
    section = output.split("Items here:\n", 1)[1].split("\n\n", 1)[0]
    for item in re.findall(r"^  - (.+)$", section, re.MULTILINE):
        require("You pick up" in session.command("take " + item),
                "Could not collect visible item " + item)


def fight(session, enemy_stats):
    output = session.command("look")
    enemy = re.search(r"\[!\] (.+) is here! \(HP: (\d+)\)", output)
    if not enemy:
        return
    name, health = enemy.group(1), int(enemy.group(2))
    stats = session.stats()
    damage = max(1, enemy_stats[(stats["floor"], name)]["enemy_attack"] - stats["armor"])
    while health > 0:
        # Heal only when another nonlethal strike would otherwise kill the
        # player. This preserves scarce supplies across up to five floors.
        if health > stats["attack"] and stats["hp"] <= damage:
            inventory = session.inventory()
            potion = next((item for item in ("health potion", "greater health potion")
                           if item in inventory), None)
            require(potion is not None, f"No healing available against {name}: {stats}")
            require("You drink" in session.command("use " + potion), "Potion was not consumed")
            stats = session.stats()
        response = session.command("attack")
        health = max(0, health - stats["attack"])
        if health == 0:
            require(f"The {name} collapses!" in response, "Enemy survived its lethal strike")
        stats = session.stats()


def walk(session, rooms, steps, enemy_stats):
    for direction, destination in steps:
        collect_items(session)
        fight(session, enemy_stats)
        response = session.command("go " + direction)
        require(session.current == destination,
                f"Movement failed: {direction} should reach {destination}\n{response}")


def generated_win(executable, options, expected_floors, workdir):
    graph, rooms = inspect(executable, options)
    require(graph["floors"] == expected_floors, "Inspection reported the wrong floor count")
    generator = options[options.index("--generator") + 1]
    require(graph["generator"] == generator, "Generator selection was ignored")
    require(graph["weighted"] == ("--weighted" in options), "Weighted selection was ignored")
    if "--weighted" in options:
        require(any(room["terrain_cost"] > 1 for room in rooms.values()), "Weighted map has no costly terrain")
    if "--pathfinding" in options:
        require(graph["pathfinding"] == options[options.index("--pathfinding") + 1],
                "Startup pathfinding selection was ignored")
    difficulty = options[options.index("--difficulty") + 1] if "--difficulty" in options else "normal"
    initial_goblin = next(room for room in rooms.values() if room["enemy"] == "Goblin" and room["floor"] == 1)
    require(initial_goblin["enemy_hp"] == {"easy": 22, "normal": 30, "hard": 37}[difficulty],
            "Difficulty did not change enemy strength")
    enemy_stats = {(room["floor"], room["enemy"]): room for room in rooms.values()
                   if room["enemy"]}
    with Session(executable, options, workdir) as session:
        for floor in range(1, expected_floors + 1):
            require(rooms[session.current]["floor"] == floor, "Player did not enter the next floor")
            collect_items(session)
            fight(session, enemy_stats)
            session.command("rest")
            require(session.stats()["attack"] >= (20 if floor == 1 else 25 if floor == 2 else 30),
                    "Floor supplies did not equip the promised weapon upgrade")
            key_room = next(name for name, room in rooms.items()
                            if room["floor"] == floor and any("key" in item for item in room["items"]))
            walk(session, rooms, route(rooms, session.current, key_room, floor=floor), enemy_stats)
            collect_items(session)
            fight(session, enemy_stats)
            matching_key = next(item for item in rooms[key_room]["items"] if "key" in item)
            require(matching_key in session.inventory(), "Floor-specific key was not collected")
            if "leather armor" in rooms[key_room]["items"]:
                require(session.stats()["armor"] >= 2, "Collecting armor did not reduce incoming damage")
            treasury = next(name for name, room in rooms.items()
                            if room["floor"] == floor and name.endswith("Treasury"))
            walk(session, rooms,
                 route(rooms, session.current, treasury, allow_locked=True, floor=floor), enemy_stats)
            if floor < expected_floors:
                require("YOU WIN" not in "".join(session.outputs), "Won before the final floor")
                destination = rooms[treasury]["exits"]["down"]
                walk(session, rooms, [("down", destination)], enemy_stats)
        require("YOU WIN" in "".join(session.outputs), "Final Treasury did not win the game")
        require(session.process.wait(timeout=5) == 0, "Winning game exited with failure")


def map_compare_and_switch(executable, workdir):
    options = ["--seed", "42", "--width", "8", "--height", "8", "--generator", "prim",
               "--weighted", "--loops", "50", "--floors", "2"]
    graph, rooms = inspect(executable, options)
    with Session(executable, options, workdir) as session:
        output = session.command("map")
        require(f"(1/{len(rooms)})" in output, "Initial map reveals the wrong visited count")
        require("-> ?" in output, "Initial map reveals unexplored passage destinations")
        for name in rooms:
            if name != graph["start"]:
                require(name not in output, "Map leaked an unvisited room name: " + name)
        collect_items(session)
        direction, destination = next(iter(rooms[session.current]["exits"].items()))
        session.command("go " + direction)
        require(session.current == destination, "Could not explore a neighboring room")
        output = session.command("map")
        require(f"(2/{len(rooms)})" in output, "Exploration did not update the map")
        for name in rooms:
            if name not in (graph["start"], destination):
                require(name not in output, "Updated map leaked an unvisited room: " + name)
        compared = session.command("compare")
        bfs = re.search(r"BFS: (\d+) edges, cost (\d+), (\d+) rooms explored", compared)
        dijkstra = re.search(r"Dijkstra: (\d+) edges, cost (\d+), (\d+) rooms explored", compared)
        require(bfs is not None and dijkstra is not None, "Compare omitted route metrics")
        edge_route = route(rooms, session.current, graph["exit"], allow_locked=True)
        require(int(bfs.group(1)) == len(edge_route), "Compare BFS did not minimize edges")
        require(int(bfs.group(2)) == sum(rooms[name]["terrain_cost"] for _, name in edge_route),
                "Compare BFS did not report its actual route cost")
        require(int(dijkstra.group(2)) == minimum_cost(rooms, session.current, graph["exit"]),
                "Compare Dijkstra did not report the independent minimum cost")
        before = session.stats()["turn"]
        require("set to dijkstra" in session.command("pathfinding dijkstra"), "Could not switch search")
        require(session.stats()["pathfinding"] == "dijkstra", "Stats did not show Dijkstra")
        session.command("pathfinding astar")
        require(session.stats()["pathfinding"] == "dijkstra", "Invalid search changed the selection")
        require("set to bfs" in session.command("pathfinding bfs"), "Could not switch back to BFS")
        require(session.stats()["turn"] == before, "Map/compare/search selection advanced an enemy turn")


def removed_commands(executable, workdir):
    options = ["--seed", "7", "--generator", "prim", "--weighted", "--loops", "30",
               "--floors", "3", "--patrol", "--pathfinding", "dijkstra"]
    cli_help = run_game(executable, ["--help"], cwd=workdir).stdout
    require("--load" not in cli_help and "--save" not in cli_help,
            "CLI help still advertises removed persistence options")
    target = workdir / "Removed Session With Spaces.txt"
    with Session(executable, options, workdir) as session:
        collect_items(session)
        require(re.search(r"\b(save|load)\b", session.command("help"), re.IGNORECASE) is None,
                "In-game help still advertises save/load commands")
        baseline_stats = session.stats()
        baseline_inventory = session.inventory()
        baseline_room = session.current
        baseline_look = session.command("look")
        baseline_map = session.command("map")
        baseline_files = set(workdir.iterdir())
        for command in ("save", "load", f'save "{target}"', f'load "{target}"'):
            verb = command.split()[0]
            require(f"Unknown command: '{verb}'" in session.command(command),
                    f"Removed {verb} command is still handled")
            require(session.stats() == baseline_stats and session.inventory() == baseline_inventory and
                    session.current == baseline_room and session.command("look") == baseline_look and
                    session.command("map") == baseline_map,
                    f"Removed {verb} command changed the live game state")
            require(set(workdir.iterdir()) == baseline_files and not target.exists(),
                    f"Removed {verb} command created a file")
    result = run_game(executable, ["--load", str(target)], expected_code=2, cwd=workdir)
    require("Unknown option: --load" in result.stderr, "Startup --load is still a recognized option")


def camp_and_patrol(executable, workdir):
    options = ["--seed", "42", "--width", "5", "--height", "5"]
    graph, rooms = inspect(executable, options)
    stats_by_enemy = {(room["floor"], room["enemy"]): room for room in rooms.values() if room["enemy"]}
    goblin = next(name for name, room in rooms.items() if room["enemy"] == "Goblin")
    with Session(executable, options, workdir) as session:
        collect_items(session)
        require("already at full health" in session.command("rest"), "Full-health rest did not preserve camp")
        for _ in route(rooms, goblin, graph["start"]):
            session.command("wait")
        require("Goblin is here!" in session.command("look"), "Pursuer did not reach the starting camp")
        require("Defeat the enemy" in session.command("rest"), "Camp healed during combat")
        fight(session, stats_by_enemy)
        require(session.stats()["hp"] < 100, "Camp fixture did not take combat damage")
        turn = session.stats()["turn"]
        require("HP restored to 100" in session.command("rest"), "Camp did not heal after combat")
        require("already been used" in session.command("rest"), "Camp could be reused")
        require(session.stats()["hp"] == 100 and session.stats()["turn"] == turn, "Rest altered turn count or health incorrectly")
        require("This camp has already been used." in session.command("look"),
                "Room description did not retain the used-camp state")

    # A 2x2 DFS maze is a four-cell corridor: camp, Goblin cell, library,
    # locked gate. The Sentinel begins in the library. After the Goblin is
    # defeated at camp, the Sentinel must patrol into its vacated neighboring
    # cell. Visiting that cell observes movement through the public CLI.
    options = ["--seed", "0", "--width", "2", "--height", "2", "--generator", "dfs", "--patrol"]
    graph, rooms = inspect(executable, options)
    goblin = next(name for name, room in rooms.items() if room["enemy"] == "Goblin")
    sentinel = next(name for name, room in rooms.items() if room["enemy"] == "Sentinel")
    approach = route(rooms, graph["start"], goblin)
    require(len(approach) == 1 and sentinel != goblin,
            "Patrol fixture does not separate the Sentinel from the camp's neighbor")
    stats_by_enemy = {(room["floor"], room["enemy"]): room for room in rooms.values() if room["enemy"]}
    with Session(executable, options, workdir) as session:
        collect_items(session)
        session.command("wait")
        require("Goblin is here!" in session.command("look"), "Goblin did not enter the camp")
        fight(session, stats_by_enemy)
        hp = session.stats()["hp"]
        session.command("wait")
        direction, destination = approach[0]
        session.command("go " + direction)
        require(session.current == destination and destination != sentinel,
                "Could not enter the vacated Goblin room")
        require("Sentinel is here!" in session.command("look"),
                "Sentinel did not patrol out of its initial library room")
        for _ in range(12):
            response = session.command("wait")
            require("follows you" not in response, "An occupied room admitted a second roaming enemy")
            visible = re.findall(r"\[!\] (.+) is here!", session.command("look"))
            require(visible == ["Sentinel"], "The encountered Sentinel moved away or duplicated")
            require(session.stats()["hp"] == hp, "Patrol or waiting inflicted automatic combat damage")
        require("blocks your way!" in session.command("undo"), "Sentinel did not block undo during combat")


def main():
    require(len(sys.argv) == 2, "Usage: expanded_game_smoke.py PATH_TO_DUNGEON")
    executable = Path(sys.argv[1]).resolve()
    require(executable.is_file(), "Game executable does not exist")
    invalid = [
        ["--generator"], ["--generator", "kruskal"], ["--pathfinding"],
        ["--pathfinding", "astar"], ["--difficulty"], ["--difficulty", "impossible"],
        ["--loops"], ["--loops", "-1"], ["--loops", "51"], ["--loops", "10extra"],
        ["--floors"], ["--floors", "0"], ["--floors", "6"], ["--floors", "2extra"],
        ["--classic", "--generator", "prim"], ["--classic", "--weighted"],
        ["--classic", "--patrol"], ["--load"], ["--load", ""],
        ["--load", "missing.txt"], ["--load", "missing.txt", "--seed", "1"],
        ["--load", "missing.txt", "--inspect"], ["--load", "missing.txt", "--classic"],
    ]
    with tempfile.TemporaryDirectory(prefix="Dungeon Expanded Tests ") as directory:
        workdir = Path(directory)
        for arguments in invalid:
            result = run_game(executable, arguments, expected_code=2, cwd=workdir)
            require(result.stderr.strip(), "Invalid CLI options did not explain the error")
        map_compare_and_switch(executable, workdir)
        removed_commands(executable, workdir)
        camp_and_patrol(executable, workdir)
        cases = []
        for generator in ("dfs", "prim"):
            cases.append((["--seed", "0", "--generator", generator, "--difficulty", "easy"], 1))
            for floors in (2, 3, 4, 5):
                cases.append((["--seed", str(20 + floors), "--width", "5", "--height", "4",
                               "--generator", generator, "--weighted", "--loops", "30",
                               "--floors", str(floors), "--patrol", "--pathfinding",
                               "dijkstra" if floors % 2 else "bfs"], floors))
            for floors in (1, 3, 5):
                cases.append((["--seed", str(70 + floors), "--width", "5", "--height", "4",
                               "--generator", generator, "--weighted", "--loops", "50",
                               "--floors", str(floors), "--patrol", "--difficulty", "hard",
                               "--pathfinding", "dijkstra"], floors))
        for options, floors in cases:
            try:
                generated_win(executable, options, floors, workdir)
            except (RuntimeError, ValueError, KeyError) as error:
                raise RuntimeError(f"Winning case {options}: {error}") from error
    print(f"PASS: {len(cases)} expanded winning playthroughs, {len(invalid)} CLI rejections, "
          "map privacy, independent route costs, search switching, equipment, camp guards, "
          "visible patrol movement, and removed save/load command isolation.")


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, ValueError, KeyError, StopIteration, subprocess.TimeoutExpired,
            BrokenPipeError, OSError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        sys.exit(1)
