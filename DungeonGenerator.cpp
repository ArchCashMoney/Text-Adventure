#include "DungeonGenerator.h"

#include <algorithm>
#include <array>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {

const std::array<std::string, 4> direction{{"north", "east", "south", "west"}};
const std::array<int, 4> dx{{0, 1, 0, -1}};
const std::array<int, 4> dy{{-1, 0, 1, 0}};
using GridEdges = std::vector<std::array<int, 4>>;

int neighbor(int cell, int d, int width, int height) {
    const int x = cell % width + dx[d];
    const int y = cell / width + dy[d];
    return x >= 0 && x < width && y >= 0 && y < height ? y * width + x : -1;
}

void connect(GridEdges& edges, int from, int d, int to) {
    edges[from][d] = to;
    edges[to][(d + 2) % 4] = from;
}

void depthFirstTree(GridEdges& edges, std::vector<int>& depth,
                    int width, int height, std::mt19937& random) {
    std::vector<bool> visited(edges.size(), false);
    std::vector<int> stack{0};
    visited[0] = true;
    // Iterative DFS retains the original generator's random choices, while
    // avoiding recursive stack growth on the maximum supported grid.
    while (!stack.empty()) {
        const int here = stack.back();
        std::vector<int> choices;
        for (int d = 0; d < 4; ++d) {
            const int next = neighbor(here, d, width, height);
            if (next != -1 && !visited[next]) choices.push_back(d);
        }
        if (choices.empty()) {
            stack.pop_back();
            continue;
        }
        std::uniform_int_distribution<std::size_t> pick(0, choices.size() - 1);
        const int d = choices[pick(random)];
        const int next = neighbor(here, d, width, height);
        connect(edges, here, d, next);
        visited[next] = true;
        depth[next] = depth[here] + 1;
        stack.push_back(next);
    }
}

void primTree(GridEdges& edges, std::vector<int>& depth,
              int width, int height, std::mt19937& random) {
    // Randomized Prim grows one connected tree by selecting a random frontier
    // edge. Edges whose destination was added earlier are discarded.
    std::vector<bool> visited(edges.size(), false);
    std::vector<std::pair<int, int>> frontier;
    auto addFrontier = [&](int cell) {
        for (int d = 0; d < 4; ++d) {
            const int next = neighbor(cell, d, width, height);
            if (next != -1 && !visited[next]) frontier.emplace_back(cell, d);
        }
    };
    visited[0] = true;
    addFrontier(0);
    while (!frontier.empty()) {
        std::uniform_int_distribution<std::size_t> pick(0, frontier.size() - 1);
        const std::size_t selected = pick(random);
        const auto edge = frontier[selected];
        frontier[selected] = frontier.back();
        frontier.pop_back();
        const int next = neighbor(edge.first, edge.second, width, height);
        if (visited[next]) continue;
        connect(edges, edge.first, edge.second, next);
        visited[next] = true;
        depth[next] = depth[edge.first] + 1;
        addFrontier(next);
    }
}

void addConnections(GridEdges& edges, int width, int height, int gate,
                    int percentage, std::mt19937& random) {
    if (percentage == 0) return;
    std::vector<std::pair<int, int>> candidates;
    for (int cell = 0; cell < width * height; ++cell) {
        if (cell == gate) continue;
        for (const int d : {1, 2}) { // East/south visits each possible edge once.
            const int next = neighbor(cell, d, width, height);
            if (next != -1 && next != gate && edges[cell][d] == -1)
                candidates.emplace_back(cell, d);
        }
    }
    std::shuffle(candidates.begin(), candidates.end(), random);
    // Round up so a nonzero request adds a loop whenever a safe edge exists.
    const std::size_t additions = (candidates.size() * percentage + 99) / 100;
    for (std::size_t i = 0; i < additions; ++i) {
        const auto edge = candidates[i];
        connect(edges, edge.first, edge.second,
                neighbor(edge.first, edge.second, width, height));
    }
}

std::string floorName(int floor, const std::string& name) {
    return floor == 1 ? name : "Floor " + std::to_string(floor) + " " + name;
}

std::string floorKey(int floor) {
    return floor == 1 ? "iron key" : "floor " + std::to_string(floor) + " key";
}

int scaledStat(int value, int difficulty) {
    if (difficulty == 0) return std::max(1, value * 3 / 4);
    if (difficulty == 2) return value * 5 / 4;
    return value;
}

void addFloor(GeneratedDungeon& dungeon, int width, int height, int floor,
              const GenerationOptions& options, std::mt19937& random) {
    const int count = width * height;
    GridEdges edges(count);
    for (auto& exits : edges) exits.fill(-1);
    std::vector<int> depth(count, 0);
    if (options.algorithm == GenerationAlgorithm::Prim)
        primTree(edges, depth, width, height, random);
    else
        depthFirstTree(edges, depth, width, height, random);

    // A deepest vertex of either rooted tree is a leaf. Keep that leaf out of
    // all optional loop edges, so its lock never blocks access to the key and
    // no alternate route can bypass the boss passage.
    const int gate = static_cast<int>(std::max_element(depth.begin(), depth.end()) - depth.begin());
    int library = -1;
    for (int i = 1; i < count; ++i)
        if (i != gate && (library == -1 || depth[i] > depth[library])) library = i;
    addConnections(edges, width, height, gate, options.extraConnections, random);

    std::vector<std::string> names(count);
    for (int i = 0; i < count; ++i)
        names[i] = floorName(floor, "Chamber " + std::to_string(i % width) + "," +
                                      std::to_string(i / width));
    names[0] = floorName(floor, "Cave Entrance");
    names[gate] = floorName(floor, "Stone Gate");
    names[library] = floorName(floor, "Ancient Library");
    const std::string key = floorKey(floor);
    const std::string lairName = floorName(floor, "Dragon's Lair");
    const std::string treasuryName = floorName(floor, "Treasury");
    for (int i = 0; i < count; ++i) {
        Room room(names[i], "Rough stone walls surround you. Passages connect this chamber to the dungeon.");
        room.floor = floor;
        room.requiredKey = key;
        for (int d = 0; d < 4; ++d)
            if (edges[i][d] != -1) room.exits[direction[d]] = names[edges[i][d]];
        dungeon.rooms.emplace(room.name, room);
    }
    Room& start = dungeon.rooms.at(names[0]);
    start.description = floor == 1
        ? "Daylight fades behind you. A sword and a healing potion lie beside the entrance."
        : "Stairs reach a quiet landing. Fresh supplies and a safe camp await.";
    start.camp = true;
    start.items = {floor == 1 ? "iron sword" : floor == 2 ? "steel sword" : "enchanted sword",
                   floor == 1 ? "health potion" : "greater health potion"};
    if (options.difficulty == 2) start.items.push_back("health potion");
    Room& keyRoom = dungeon.rooms.at(names[library]);
    keyRoom.description = "Dusty shelves line the walls. A " + key + " hangs on a hook.";
    keyRoom.items = {key};
    if (options.floors > 1 || options.patrolEnemies || options.difficulty != 1)
        keyRoom.items.push_back("leather armor");
    if (options.difficulty == 2) keyRoom.items.push_back("greater health potion");
    Room& gateRoom = dungeon.rooms.at(names[gate]);
    gateRoom.description = "A locked iron gate guards the route to the dragon and the Treasury.";
    gateRoom.locked = true;

    int extension = 0;
    while (edges[gate][extension] != -1) ++extension;
    gateRoom.exits[direction[extension]] = lairName;
    Room dragon(lairName, "A massive dragon guards the final passage to the Treasury!");
    dragon.floor = floor;
    dragon.requiredKey = key;
    dragon.exits[direction[(extension + 2) % 4]] = gateRoom.name;
    dragon.exits[direction[extension]] = treasuryName;
    dragon.enemy = "Dragon";
    dragon.enemyHP = scaledStat(80 + 10 * (floor - 1), options.difficulty);
    dragon.enemyAttack = scaledStat(20 + 2 * (floor - 1), options.difficulty);
    dragon.enemyBehavior = "stationary";
    Room treasury(treasuryName, floor == options.floors
        ? "Gold and jewels fill the chamber. Daylight marks your escape.\n*** YOU WIN! ***"
        : "Gold and jewels fill the chamber. A staircase descends to another floor.");
    treasury.floor = floor;
    treasury.requiredKey = key;
    treasury.exits[direction[(extension + 2) % 4]] = lairName;
    dungeon.rooms.emplace(dragon.name, dragon);
    dungeon.rooms.emplace(treasury.name, treasury);

    std::vector<int> enemyCells;
    for (int i = 1; i < count; ++i)
        if (i != gate && i != library) enemyCells.push_back(i);
    std::uniform_int_distribution<std::size_t> pickEnemy(0, enemyCells.size() - 1);
    const int goblinCell = enemyCells[pickEnemy(random)];
    Room& goblin = dungeon.rooms.at(names[goblinCell]);
    goblin.enemy = "Goblin";
    goblin.enemyHP = scaledStat(30 + 5 * (floor - 1), options.difficulty);
    goblin.enemyAttack = scaledStat(8 + (floor - 1), options.difficulty);
    goblin.enemyBehavior = "pursue";
    if (options.patrolEnemies) {
        std::vector<int> patrolCells;
        for (int i = 1; i < count; ++i)
            if (i != gate && i != goblinCell) patrolCells.push_back(i);
        std::uniform_int_distribution<std::size_t> pickPatrol(0, patrolCells.size() - 1);
        Room& patrol = dungeon.rooms.at(names[patrolCells[pickPatrol(random)]]);
        patrol.enemy = "Sentinel";
        patrol.enemyHP = scaledStat(20, options.difficulty);
        patrol.enemyAttack = scaledStat(6, options.difficulty);
        patrol.enemyBehavior = "patrol";
    }
    if (options.weighted) {
        std::uniform_int_distribution<int> terrain(1, 4);
        for (int i = 1; i < count; ++i)
            if (i != gate && i != library) dungeon.rooms.at(names[i]).terrainCost = terrain(random);
    }
    if (floor > 1) {
        Room& previousExit = dungeon.rooms.at(floorName(floor - 1, "Treasury"));
        previousExit.exits["down"] = names[0];
        dungeon.rooms.at(names[0]).exits["up"] = previousExit.name;
    }
}

} // namespace

GeneratedDungeon generateDungeon(int width, int height, std::uint32_t seed,
                                 const GenerationOptions& options) {
    if (width < 2 || height < 2 || width > 40 || height > 40)
        throw std::invalid_argument("Width and height must each be between 2 and 40.");
    if (options.algorithm != GenerationAlgorithm::DepthFirst && options.algorithm != GenerationAlgorithm::Prim)
        throw std::invalid_argument("Unknown dungeon generation algorithm.");
    if (options.extraConnections < 0 || options.extraConnections > 50)
        throw std::invalid_argument("Extra connections must be between 0 and 50 percent.");
    if (options.floors < 1 || options.floors > 5)
        throw std::invalid_argument("Floors must be between 1 and 5.");
    if (options.difficulty < 0 || options.difficulty > 2)
        throw std::invalid_argument("Difficulty must be 0 (easy), 1 (normal), or 2 (hard).");

    GeneratedDungeon dungeon{{}, "Cave Entrance", floorName(options.floors, "Treasury"), seed};
    dungeon.rooms.reserve(static_cast<std::size_t>((width * height + 2) * options.floors));
    std::mt19937 random(seed);
    for (int floor = 1; floor <= options.floors; ++floor)
        addFloor(dungeon, width, height, floor, options, random);
    return dungeon;
}
