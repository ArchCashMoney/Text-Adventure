#!/bin/zsh
cd -- "$(dirname -- "$0")" || exit 1
if [[ -x ./dungeon ]]; then
    game=./dungeon
else
    make all || exit 1
    game=./build/dungeon
fi
exec "$game" --generator prim --weighted --loops 25 --floors 3 --pathfinding dijkstra --patrol "$@"
