# Text Adventure

A C++17 terminal adventure extending Andrew Thomas's original COSC 202 game
with procedural generation, graph algorithms, multiple floors, and weighted terrain.

## Start playing

On the prepared Mac copy, double-click **Play Text Adventure.command**. It
starts a three-floor game with randomized Prim generation, weighted terrain,
extra passages, Dijkstra pursuit, and patrolling enemies. A fresh seed is
printed for each run. Each launch starts a new game. The `dungeon` executable
also runs directly.

To build from source (macOS or a lab system with a C++17 compiler and Make):

```sh
make
./build/dungeon --seed 42
```

A direct build without Make:

```sh
c++ -std=c++17 -O2 -Wall -Wextra -Wpedantic main.cpp Game.cpp DungeonGenerator.cpp Pathfinding.cpp -o dungeon
./dungeon --seed 42
```

Take the sword before exploring. Find the key on each floor, open its Stone
Gate, defeat its Dragon, and reach the last floor's Treasury. Earlier
Treasuries have `down` stairs; they do not end the game.

## Commands

| Command | Action |
| --- | --- |
| `look`, `inventory`, `stats`, `help` | Inspect the room, inventory, character, and commands |
| `north/south/east/west` or `n/s/e/w` | Move through a passage |
| `up/down` or `u/d` | Use stairs between floors |
| `take iron sword`, `take iron key` | Pick up an item by its full name |
| `attack` | Fight; a surviving enemy counterattacks |
| `use health potion` | Restore up to 40 HP |
| `use greater health potion` | Restore up to 70 HP |
| `undo` | Backtrack one successful move; a living enemy blocks it |
| `wait` | Allow roaming enemies to move one step |
| `rest` | Restore 100 HP once at a safe camp, after clearing any enemy |
| `map` | Show discovered rooms and known passages; unexplored destinations remain `?` |
| `pathfinding bfs` / `pathfinding dijkstra` | Change the pursuit algorithm |
| `compare` | Compare both routes to the final Treasury, assuming gates are open |
| `quit` | End the session |

Swords equip automatically: iron (20 attack), steel (25), enchanted (30).
Leather armor reduces counterattack damage by two, to a minimum of one.
Each floor has its own key; later keys are named `floor 2 key`, and so on.
Keys remain in inventory and gates stay unlocked. Camps can be used once
when health is below 100.

The Goblin pursues; an optional Sentinel patrols; the Dragon guards its lair.
Roamers move after a successful move, successful undo, or wait. Taking items,
healing, looking, and attacks do not advance roaming turns. An arriving enemy
starts an encounter without an automatic hit. All living enemies block movement
and undo. Roamers stay on the current floor and cannot enter a locked or
occupied destination.

## Choose a world

```sh
./build/dungeon --generator dfs --seed 42
./build/dungeon --generator prim --seed 42
./build/dungeon --generator prim --weighted --loops 30 --floors 3 --pathfinding dijkstra --patrol --seed 42
./build/dungeon --difficulty hard --floors 5 --seed 42
./build/dungeon --classic
./build/dungeon --help
```

Options:

- `--width 2..40 --height 2..40`: grid dimensions; default 5x5.
- `--generator dfs|prim`: randomized DFS or randomized Prim; default DFS.
- `--weighted`: terrain entry costs from 1 to 4; otherwise every edge costs one.
- `--loops 0..50`: percentage of eligible extra grid passages, excluding the gate.
  Default zero; a nonzero percentage rounds up if a safe extra edge exists.
- `--floors 1..5`: connected floors, each with a key, gate, boss, and safe camp.
- `--difficulty easy|normal|hard`: monster strength; normal is the default.
  Hard mode supplies additional healing. Monsters also grow stronger by floor.
- `--patrol`: add a patrolling Sentinel on each floor.
- `--pathfinding bfs|dijkstra`: enemy search; default BFS.
- `--seed UINT32`: reproduce a layout within the same standard-library implementation.
- `--inspect`: output the generated graph as JSON for testing; reveals the map.
- `--classic`: retain the original seven-room map and stationary enemies.

BFS minimizes passage count. Dijkstra minimizes the sum of entered rooms'
terrain costs. Both move an enemy one edge per movement turn; terrain is a
route preference, rather than a separate damage or movement-delay system.
A discovered-room map is an adjacency view, not a physical grid drawing.
The boss and Treasury form an abstract branch extending each rectangular grid.

## Verify and compare algorithms

Python 3 is required only for gameplay tests. No third-party packages are used.

```sh
make test
make build/benchmark
./build/benchmark > docs/benchmark-results-expanded.csv
```

The tests cover generated topology, key-before-lock access, floor progression,
weighted shortest paths, full winning playthroughs, classic mode, patrol and
pursuit timing, map discovery, equipment, and camps.

The benchmark compares both generation algorithms and BFS/Dijkstra on 128
identical-input layouts. It records generation time, room/edge counts, search
time, vertices explored, path lengths, and terrain cost. See
[algorithm notes](docs/algorithm-notes.md) and the
[proposal and milestone feature map](docs/feature-map.md).

## Original and new work

Original COSC 202 features: fixed world, linked-list inventory, movement,
combat, keys, undo stack, and the win condition. Baseline commit `4f4e85b`
preserves that source.

New work: `DungeonGenerator.*`, `Pathfinding.*`, generator and
search selection, multiple floors, enemy behaviors, weighted routes, equipment,
camps, discovered map, validation, benchmarks, and build tooling.
`Room.h` adds the new state fields. `LinkedList.h` disables accidental shallow
copying. Original `Writeup.txt`, `log.txt`,
archives, and the old `Room` binary on the Desktop are historical files, not
new work evidence.

VS Code tasks build the entire game with Make rather than compiling just the
active source file. Build artifacts are excluded from Git.
