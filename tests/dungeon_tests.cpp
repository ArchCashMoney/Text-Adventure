#include "DungeonGenerator.h"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <map>
#include <queue>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

std::string opposite(const std::string& direction) {
    if (direction == "north") return "south";
    if (direction == "south") return "north";
    if (direction == "east") return "west";
    if (direction == "west") return "east";
    if (direction == "up") return "down";
    if (direction == "down") return "up";
    throw std::runtime_error("Unknown cardinal direction: " + direction);
}

std::string signature(const GeneratedDungeon& dungeon, bool includeContent) {
    // Sorting removes unordered_map iteration order from the comparison.
    std::map<std::string, Room> sortedRooms(dungeon.rooms.begin(), dungeon.rooms.end());
    std::ostringstream result;
    result << dungeon.startRoom << '\n' << dungeon.exitRoom << '\n';
    for (const auto& entry : sortedRooms) {
        const Room& room = entry.second;
        result << entry.first << '\n';
        std::map<std::string, std::string> sortedExits(room.exits.begin(), room.exits.end());
        for (const auto& edge : sortedExits)
            result << edge.first << ':' << edge.second << '\n';
        if (includeContent) {
            result << room.name << '\n' << room.description << '\n'
                   << room.locked << ':' << room.visited << ':' << room.enemy << ':'
                   << room.enemyHP << ':' << room.enemyAttack << ':' << room.enemyBehavior << ':'
                   << room.terrainCost << ':' << room.floor << ':' << room.requiredKey << ':'
                   << room.camp << ':' << room.rested << '\n';
            for (const std::string& item : room.items) result << "item:" << item << '\n';
        }
    }
    return result.str();
}

std::unordered_set<std::string> reachable(const GeneratedDungeon& dungeon,
                                        bool blockGate,
                                        bool gridOnly) {
    std::queue<std::string> pending;
    std::unordered_set<std::string> seen;
    pending.push(dungeon.startRoom);
    seen.insert(dungeon.startRoom);
    while (!pending.empty()) {
        const std::string name = pending.front();
        pending.pop();
        for (const auto& edge : dungeon.rooms.at(name).exits) {
            const std::string& next = edge.second;
            if (blockGate && next == "Stone Gate") continue;
            if (gridOnly && (next == "Dragon's Lair" || next == "Treasury")) continue;
            if (seen.insert(next).second) pending.push(next);
        }
    }
    return seen;
}

void verifyDungeon(int width, int height, std::uint32_t seed) {
    const GeneratedDungeon dungeon = generateDungeon(width, height, seed);
    const std::size_t gridCount = static_cast<std::size_t>(width * height);
    require(dungeon.rooms.size() == gridCount + 2, "Incorrect number of rooms");
    require(dungeon.seed == seed, "Returned seed differs from requested seed");
    require(dungeon.startRoom == "Cave Entrance", "Incorrect start room");
    require(dungeon.exitRoom == "Treasury", "Incorrect exit room");
    for (const std::string& name : {"Cave Entrance", "Stone Gate", "Ancient Library",
                                    "Dragon's Lair", "Treasury"})
        require(dungeon.rooms.count(name) == 1, "Required room is missing: " + name);

    std::size_t directedEdges = 0;
    int keyCount = 0;
    int swordCount = 0;
    int potionCount = 0;
    int lockedCount = 0;
    int goblinCount = 0;
    int dragonCount = 0;
    std::string keyRoom;
    for (const auto& entry : dungeon.rooms) {
        const std::string& name = entry.first;
        const Room& room = entry.second;
        require(room.name == name, "Room name differs from its map key");
        require(!room.description.empty(), "Room has no description");
        require(!room.visited, "New room is already marked visited");
        if (room.locked) {
            ++lockedCount;
            require(name == "Stone Gate", "A room other than the gate is locked");
        }
        std::set<std::string> destinations;
        for (const auto& edge : room.exits) {
            ++directedEdges;
            require(edge.second != name, "Room has a self edge");
            require(dungeon.rooms.count(edge.second) == 1, "Exit points to a missing room");
            require(destinations.insert(edge.second).second, "Duplicate exit destination");
            const Room& destination = dungeon.rooms.at(edge.second);
            const std::string reverse = opposite(edge.first);
            const auto reverseEdge = destination.exits.find(reverse);
            require(reverseEdge != destination.exits.end() && reverseEdge->second == name,
                    "Exit lacks the correct reciprocal cardinal direction");
        }
        for (const std::string& item : room.items) {
            if (item == "iron key") { ++keyCount; keyRoom = name; }
            if (item == "iron sword") ++swordCount;
            if (item == "health potion") ++potionCount;
        }
        if (room.enemy == "Goblin") {
            ++goblinCount;
            require(name != dungeon.startRoom && name != "Stone Gate" &&
                    name != "Dragon's Lair" && name != "Treasury" && !room.locked,
                    "Goblin is outside the unlocked non-start grid rooms");
            require(room.enemyHP == 30 && room.enemyAttack == 8, "Incorrect goblin stats");
        } else if (room.enemy == "Dragon") {
            ++dragonCount;
            require(name == "Dragon's Lair", "Dragon is outside its lair");
            require(room.enemyHP == 80 && room.enemyAttack == 20, "Incorrect dragon stats");
        } else {
            require(room.enemy.empty(), "Unexpected enemy type");
            require(room.enemyHP == 0 && room.enemyAttack == 0, "Empty room has enemy stats");
        }
    }
    require(lockedCount == 1, "Expected exactly one locked gate");
    require(goblinCount == 1 && dragonCount == 1, "Incorrect enemy count");
    require(keyCount == 1 && swordCount == 1 && potionCount == 1,
            "Required key, sword, or potion is missing or duplicated");
    require(keyRoom == "Ancient Library", "Key is outside the library");
    const Room& start = dungeon.rooms.at(dungeon.startRoom);
    require(std::find(start.items.begin(), start.items.end(), "iron sword") != start.items.end(),
            "Starting room lacks the sword");
    require(std::find(start.items.begin(), start.items.end(), "health potion") != start.items.end(),
            "Starting room lacks the potion");

    const auto allReachable = reachable(dungeon, false, false);
    require(allReachable.size() == dungeon.rooms.size(), "Dungeon is disconnected");
    require(directedEdges == 2 * (dungeon.rooms.size() - 1),
            "Dungeon graph is not an undirected tree");
    const auto unlocked = reachable(dungeon, true, true);
    require(unlocked.size() == gridCount - 1, "Gate blocks another grid room");
    require(unlocked.count(keyRoom) == 1, "Key cannot be reached before unlocking gate");
    require(reachable(dungeon, false, true).size() == gridCount, "Grid is disconnected");

    const Room& gate = dungeon.rooms.at("Stone Gate");
    const Room& dragon = dungeon.rooms.at("Dragon's Lair");
    const Room& treasury = dungeon.rooms.at("Treasury");
    require(gate.exits.size() == 2, "Gate is not a terminal grid leaf plus the boss passage");
    require(dragon.exits.size() == 2, "Dragon's lair has an unexpected passage");
    require(treasury.exits.size() == 1, "Treasury has an unexpected passage");
    std::string forward;
    int gridNeighbors = 0;
    for (const auto& edge : gate.exits) {
        if (edge.second == "Dragon's Lair") forward = edge.first;
        else {
            require(edge.second != "Treasury", "Gate bypasses dragon");
            ++gridNeighbors;
        }
    }
    require(gridNeighbors == 1 && !forward.empty(), "Invalid gate-to-boss connection");
    require(dragon.exits.count(forward) == 1 && dragon.exits.at(forward) == "Treasury",
            "Boss passage does not continue to Treasury in the same direction");

    // Assign coordinates from cardinal edges to verify that grid paths never
    // occupy the same cell or contradict the requested rectangular dimensions.
    std::map<std::string, std::pair<int, int>> coordinates;
    std::set<std::pair<int, int>> occupied;
    std::queue<std::string> pending;
    coordinates[dungeon.startRoom] = {0, 0};
    occupied.insert({0, 0});
    pending.push(dungeon.startRoom);
    int minX = 0, maxX = 0, minY = 0, maxY = 0;
    while (!pending.empty()) {
        const std::string name = pending.front();
        pending.pop();
        const auto current = coordinates.at(name);
        for (const auto& edge : dungeon.rooms.at(name).exits) {
            if (edge.second == "Dragon's Lair" || edge.second == "Treasury") continue;
            auto next = current;
            if (edge.first == "east") ++next.first;
            if (edge.first == "west") --next.first;
            if (edge.first == "south") ++next.second;
            if (edge.first == "north") --next.second;
            const auto known = coordinates.find(edge.second);
            if (known != coordinates.end()) {
                require(known->second == next, "Grid has inconsistent coordinates");
                continue;
            }
            require(occupied.insert(next).second, "Grid places two rooms on the same cell");
            coordinates[edge.second] = next;
            minX = std::min(minX, next.first); maxX = std::max(maxX, next.first);
            minY = std::min(minY, next.second); maxY = std::max(maxY, next.second);
            pending.push(edge.second);
        }
    }
    require(coordinates.size() == gridCount, "Grid coordinate traversal missed a room");
    require(maxX - minX + 1 == width && maxY - minY + 1 == height,
            "Grid does not match requested width and height");
    require(signature(dungeon, true) == signature(generateDungeon(width, height, seed), true),
            "Repeating a seed did not reproduce the dungeon");
}

std::string namedFloor(int floor, const std::string& name) {
    return floor == 1 ? name : "Floor " + std::to_string(floor) + " " + name;
}

std::unordered_set<std::string> reachableOnFloor(const GeneratedDungeon& dungeon, int floor,
                                               const std::string& blocked) {
    std::queue<std::string> pending;
    std::unordered_set<std::string> seen;
    const std::string start = namedFloor(floor, "Cave Entrance");
    pending.push(start);
    seen.insert(start);
    while (!pending.empty()) {
        const std::string here = pending.front();
        pending.pop();
        for (const auto& edge : dungeon.rooms.at(here).exits) {
            if (edge.second == blocked || dungeon.rooms.at(edge.second).floor != floor) continue;
            if (seen.insert(edge.second).second) pending.push(edge.second);
        }
    }
    return seen;
}

bool hasItem(const Room& room, const std::string& item) {
    return std::find(room.items.begin(), room.items.end(), item) != room.items.end();
}

void verifyExpandedDungeon(int width, int height, std::uint32_t seed,
                          const GenerationOptions& options) {
    const GeneratedDungeon dungeon = generateDungeon(width, height, seed, options);
    const std::size_t perFloor = static_cast<std::size_t>(width * height + 2);
    require(dungeon.rooms.size() == perFloor * options.floors, "Expanded room count is incorrect");
    require(dungeon.exitRoom == namedFloor(options.floors, "Treasury"), "Final floor exit is incorrect");
    require(dungeon.startRoom == "Cave Entrance" && dungeon.seed == seed, "Expanded metadata is incorrect");
    require(reachable(dungeon, false, false).size() == dungeon.rooms.size(),
            "Expanded dungeon is disconnected");
    require(signature(dungeon, true) == signature(generateDungeon(width, height, seed, options), true),
            "Expanded options are not deterministic");
    std::size_t edges = 0;
    for (const auto& entry : dungeon.rooms) {
        const Room& room = entry.second;
        require(room.name == entry.first && !room.description.empty(), "Invalid expanded room identity");
        require(room.floor >= 1 && room.floor <= options.floors, "Room has an invalid floor");
        require(!room.visited && !room.rested, "New room has progressed state");
        require(room.terrainCost >= 1 && room.terrainCost <= (options.weighted ? 4 : 1),
                "Room terrain cost is outside its allowed range");
        require(room.requiredKey == (room.floor == 1 ? "iron key" :
            "floor " + std::to_string(room.floor) + " key"), "Room uses the wrong floor key");
        if (room.floor > 1)
            require(room.name.rfind("Floor " + std::to_string(room.floor) + " ", 0) == 0,
                    "Later-floor room name is not prefixed");
        for (const auto& edge : room.exits) {
            ++edges;
            require(dungeon.rooms.count(edge.second) == 1, "Expanded exit points to a missing room");
            const Room& next = dungeon.rooms.at(edge.second);
            const std::string reverse = opposite(edge.first);
            require(next.exits.count(reverse) == 1 && next.exits.at(reverse) == room.name,
                    "Expanded exit lacks its reciprocal direction");
            if (next.floor != room.floor) {
                require((edge.first == "down" && next.floor == room.floor + 1) ||
                        (edge.first == "up" && next.floor == room.floor - 1),
                        "Stairs skip a floor or use the wrong direction");
                require((edge.first == "down" && room.name == namedFloor(room.floor, "Treasury") &&
                         next.name == namedFloor(next.floor, "Cave Entrance")) ||
                        (edge.first == "up" && room.name == namedFloor(room.floor, "Cave Entrance") &&
                         next.name == namedFloor(next.floor, "Treasury")),
                        "Stairs bypass a floor's exit sequence");
            } else {
                require(edge.first != "up" && edge.first != "down", "Stairs stay on the same floor");
            }
        }
    }
    if (options.extraConnections == 0)
        require(edges == 2 * (dungeon.rooms.size() - 1), "Expanded tree has the wrong edge count");
    else
        require(edges >= 2 * (dungeon.rooms.size() - 1), "Loop option removed a spanning-tree edge");

    for (int floor = 1; floor <= options.floors; ++floor) {
        const Room& start = dungeon.rooms.at(namedFloor(floor, "Cave Entrance"));
        const Room& library = dungeon.rooms.at(namedFloor(floor, "Ancient Library"));
        const Room& gate = dungeon.rooms.at(namedFloor(floor, "Stone Gate"));
        const Room& dragon = dungeon.rooms.at(namedFloor(floor, "Dragon's Lair"));
        const Room& treasury = dungeon.rooms.at(namedFloor(floor, "Treasury"));
        const std::string key = floor == 1 ? "iron key" : "floor " + std::to_string(floor) + " key";
        require(start.camp && start.enemy.empty() && !start.locked, "Floor lacks a safe starting camp");
        require(hasItem(start, floor == 1 ? "iron sword" : floor == 2 ? "steel sword" : "enchanted sword"),
                "Floor start lacks its weapon upgrade");
        require(hasItem(start, floor == 1 ? "health potion" : "greater health potion"),
                "Floor start lacks healing supplies");
        require(hasItem(library, key) && !library.locked, "Floor library lacks its reachable key");
        require(gate.locked && gate.exits.size() == 2, "Optional edges changed the locked leaf gate");
        require(start.terrainCost == 1 && library.terrainCost == 1 && gate.terrainCost == 1 &&
                dragon.terrainCost == 1 && treasury.terrainCost == 1, "Special rooms have nonunit terrain");
        const auto beforeGate = reachableOnFloor(dungeon, floor, gate.name);
        require(beforeGate.size() == static_cast<std::size_t>(width * height - 1) &&
                beforeGate.count(library.name) == 1 && beforeGate.count(treasury.name) == 0,
                "A floor key is inaccessible or its gate can be bypassed");
        require(reachableOnFloor(dungeon, floor, dragon.name).count(treasury.name) == 0,
                "A floor allows bypassing the boss");
        require((treasury.description.find("YOU WIN") != std::string::npos) == (floor == options.floors),
                "An intermediate floor reports a premature win");
        require(treasury.exits.count("down") == (floor < options.floors ? 1U : 0U),
                "Missing or extra downward staircase");
        require(start.exits.count("up") == (floor > 1 ? 1U : 0U), "Missing or extra upward staircase");
        int keys = 0, goblins = 0, dragons = 0, sentinels = 0, camps = 0, locks = 0;
        std::size_t roomCount = 0;
        for (const auto& entry : dungeon.rooms) {
            const Room& room = entry.second;
            if (room.floor != floor) continue;
            ++roomCount;
            keys += static_cast<int>(std::count(room.items.begin(), room.items.end(), key));
            camps += room.camp ? 1 : 0;
            locks += room.locked ? 1 : 0;
            if (room.enemy == "Goblin") {
                ++goblins;
                require(room.enemyBehavior == "pursue" && !room.locked && room.name != start.name,
                        "Goblin lacks valid pursuing behavior or placement");
            } else if (room.enemy == "Dragon") {
                ++dragons;
                require(room.name == dragon.name && room.enemyBehavior == "stationary",
                        "Dragon placement or behavior is incorrect");
            } else if (room.enemy == "Sentinel") {
                ++sentinels;
                require(room.enemyBehavior == "patrol" && !room.locked && room.name != start.name &&
                        room.name != dragon.name && room.name != treasury.name,
                        "Sentinel lacks valid patrol behavior or placement");
            } else {
                require(room.enemy.empty() && room.enemyHP == 0 && room.enemyAttack == 0,
                        "Unexpected expanded enemy state");
            }
            if (!room.enemy.empty()) require(room.enemyHP > 0 && room.enemyAttack > 0,
                                            "Enemy lacks positive combat stats");
        }
        require(roomCount == perFloor && keys == 1 && camps == 1 && locks == 1,
                "Floor room, key, camp, or lock counts are incorrect");
        require(goblins == 1 && dragons == 1 && sentinels == (options.patrolEnemies ? 1 : 0),
                "Expanded enemy counts are incorrect");
        const int baseDragonHP = 80 + 10 * (floor - 1);
        const int baseDragonAttack = 20 + 2 * (floor - 1);
        if (options.difficulty == 1)
            require(dragon.enemyHP == baseDragonHP && dragon.enemyAttack == baseDragonAttack,
                    "Normal monsters do not scale with floor");
        if (options.difficulty == 0)
            require(dragon.enemyHP < baseDragonHP && dragon.enemyAttack < baseDragonAttack,
                    "Easy difficulty did not reduce monster stats");
        if (options.difficulty == 2) {
            require(dragon.enemyHP > baseDragonHP && dragon.enemyAttack > baseDragonAttack,
                    "Hard difficulty did not increase monster stats");
            require(hasItem(library, "greater health potion") && hasItem(start, "health potion"),
                    "Hard difficulty lacks its extra healing supplies");
        }

        // Both algorithms and loop variants must still occupy the requested
        // rectangular grid with consistent cardinal coordinates.
        std::map<std::string, std::pair<int, int>> coordinates{{start.name, {0, 0}}};
        std::set<std::pair<int, int>> occupied{{0, 0}};
        std::queue<std::string> pending;
        pending.push(start.name);
        int minX = 0, maxX = 0, minY = 0, maxY = 0;
        while (!pending.empty()) {
            const std::string here = pending.front(); pending.pop();
            for (const auto& edge : dungeon.rooms.at(here).exits) {
                const Room& nextRoom = dungeon.rooms.at(edge.second);
                if (nextRoom.floor != floor || nextRoom.name == dragon.name || nextRoom.name == treasury.name)
                    continue;
                auto next = coordinates.at(here);
                if (edge.first == "east") ++next.first;
                if (edge.first == "west") --next.first;
                if (edge.first == "south") ++next.second;
                if (edge.first == "north") --next.second;
                const auto known = coordinates.find(edge.second);
                if (known != coordinates.end()) {
                    require(known->second == next, "Expanded grid coordinates conflict");
                    continue;
                }
                require(occupied.insert(next).second, "Expanded grid overlaps cells");
                coordinates[edge.second] = next;
                minX = std::min(minX, next.first); maxX = std::max(maxX, next.first);
                minY = std::min(minY, next.second); maxY = std::max(maxY, next.second);
                pending.push(edge.second);
            }
        }
        require(coordinates.size() == static_cast<std::size_t>(width * height) &&
                maxX - minX + 1 == width && maxY - minY + 1 == height,
                "Expanded grid does not match its rectangular dimensions");
    }
}

std::size_t verifyExpandedOptions() {
    std::size_t checked = 0;
    for (const GenerationAlgorithm algorithm : {GenerationAlgorithm::DepthFirst, GenerationAlgorithm::Prim}) {
        for (std::uint32_t seed = 0; seed < 24; ++seed) {
            for (const int floors : {1, 3, 5}) {
                GenerationOptions options;
                options.algorithm = algorithm;
                options.weighted = seed % 2 == 0;
                options.extraConnections = seed % 3 == 0 ? 0 : seed % 3 == 1 ? 1 : 50;
                options.floors = floors;
                options.difficulty = static_cast<int>(seed % 3);
                options.patrolEnemies = seed % 2 == 0;
                verifyExpandedDungeon(seed % 2 == 0 ? 2 : 7, seed % 2 == 0 ? 2 : 5, seed, options);
                ++checked;
            }
        }
        GenerationOptions maximum;
        maximum.algorithm = algorithm;
        maximum.weighted = true;
        maximum.extraConnections = 50;
        maximum.floors = 5;
        maximum.patrolEnemies = true;
        verifyExpandedDungeon(40, 40, UINT32_MAX, maximum);
        ++checked;
    }
    GenerationOptions prim;
    prim.algorithm = GenerationAlgorithm::Prim;
    require(signature(generateDungeon(7, 5, 42), false) != signature(generateDungeon(7, 5, 42, prim), false),
            "Prim did not produce an alternative layout");
    GenerationOptions loops;
    loops.extraConnections = 50;
    const auto looped = generateDungeon(7, 5, 42, loops);
    std::size_t edges = 0;
    for (const auto& entry : looped.rooms) edges += entry.second.exits.size();
    require(edges > 2 * (looped.rooms.size() - 1), "Loop option never added a cycle");
    GenerationOptions weighted;
    weighted.weighted = true;
    const auto terrain = generateDungeon(7, 5, 42, weighted);
    require(std::any_of(terrain.rooms.begin(), terrain.rooms.end(),
        [](const auto& entry) { return entry.second.terrainCost > 1; }),
        "Weighted mode never produced varied terrain");
    return checked;
}

void verifyInvalidDimensions() {
    for (const auto& size : std::vector<std::pair<int, int>>{
            {1, 2}, {2, 1}, {0, 2}, {2, 0}, {-1, 2}, {2, -1},
            {41, 2}, {2, 41}, {1000000, 2}, {2, 1000000}}) {
        bool rejected = false;
        try {
            (void)generateDungeon(size.first, size.second, 0);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        require(rejected, "Invalid dimensions did not throw invalid_argument");
    }
    std::vector<GenerationOptions> invalid;
    for (const int value : {-1, 51}) {
        GenerationOptions options; options.extraConnections = value; invalid.push_back(options);
    }
    for (const int value : {0, 6}) {
        GenerationOptions options; options.floors = value; invalid.push_back(options);
    }
    for (const int value : {-1, 3}) {
        GenerationOptions options; options.difficulty = value; invalid.push_back(options);
    }
    GenerationOptions algorithm;
    algorithm.algorithm = static_cast<GenerationAlgorithm>(42);
    invalid.push_back(algorithm);
    for (const GenerationOptions& options : invalid) {
        bool rejected = false;
        try {
            (void)generateDungeon(2, 2, 0, options);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        require(rejected, "Invalid generation options did not throw invalid_argument");
    }
}

} // namespace

int main() {
    try {
        verifyInvalidDimensions();
        std::size_t checked = 0;
        for (const auto& size : std::vector<std::pair<int, int>>{
                {2, 2}, {3, 3}, {5, 4}, {8, 8}, {10, 6}}) {
            for (std::uint32_t seed = 0; seed < 200; ++seed) {
                try {
                    verifyDungeon(size.first, size.second, seed);
                } catch (const std::exception& error) {
                    throw std::runtime_error(std::to_string(size.first) + "x" +
                        std::to_string(size.second) + ", seed " + std::to_string(seed) +
                        ": " + error.what());
                }
                ++checked;
            }
        }
        for (std::uint32_t seed = 0; seed < 16; ++seed) {
            verifyDungeon(40, 40, seed);
            ++checked;
        }
        verifyDungeon(2, 2, UINT32_MAX);
        ++checked;
        std::set<std::string> distinctLayouts;
        for (std::uint32_t seed = 0; seed < 16; ++seed)
            distinctLayouts.insert(signature(generateDungeon(5, 4, seed), false));
        require(distinctLayouts.size() > 1, "Different seeds never change the layout");
        const std::size_t expanded = verifyExpandedOptions();
        std::cout << "PASS: " << checked << " default and " << expanded << " expanded seeded dungeons; "
                     "DFS/Prim, loops, floors, keys, terrain, difficulty, patrols, "
                     "validation, determinism, and solvability verified.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
