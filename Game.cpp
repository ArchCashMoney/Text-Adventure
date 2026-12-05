#include "Game.h"
#include "Pathfinding.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
const std::array<const char*, 6> directions{{"north", "east", "south", "west", "up", "down"}};

std::string trim(const std::string& text) {
    auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}


}

Game::Game(std::uint32_t seed, int width, int height, bool classic,
           const GenerationOptions& options, const std::string& pathfinding)
    : currentRoom("Cave Entrance"), procedural(!classic), dungeonSeed(seed),
      searchAlgorithm(pathfinding),
      generationAlgorithm(classic ? "classic" :
          (options.algorithm == GenerationAlgorithm::Prim ? "prim" : "dfs")) {
    if (pathfinding != "bfs" && pathfinding != "dijkstra")
        throw std::invalid_argument("Pathfinding must be bfs or dijkstra.");
    if (classic) buildWorld();
    else {
        auto dungeon = generateDungeon(width, height, seed, options);
        rooms = std::move(dungeon.rooms);
        currentRoom = dungeon.startRoom;
        exitRoom = dungeon.exitRoom;
    }
}

void Game::buildWorld() {

    // ---- Cave Entrance (starting room) ----
    Room caveEntrance("Cave Entrance",
        "A damp cave entrance. Moss clings to the stone walls.\n"
        "Daylight fades behind you. The only way forward is east.");
    caveEntrance.exits["east"] = "Dim Corridor";

    // ---- Dim Corridor (hub room) ----
    Room dimCorridor("Dim Corridor",
        "A dimly lit stone corridor. Torchlight flickers on the walls.\n"
        "Passages lead north, south, and east.");
    dimCorridor.exits["west"]  = "Cave Entrance";
    dimCorridor.exits["north"] = "Armory";
    dimCorridor.exits["south"] = "Ancient Library";
    dimCorridor.exits["east"]  = "Stone Gate";

    // ---- Armory (has weapon, has enemy) ----
    Room armory("Armory",
        "A cluttered armory. Rusted shields line the walls.\n"
        "An iron sword gleams on a rack — and a goblin growls in the corner!");
    armory.exits["south"]   = "Dim Corridor";
    armory.items.push_back("iron sword");
    armory.items.push_back("health potion");
    armory.enemy       = "Goblin";
    armory.enemyHP     = 30;
    armory.enemyAttack = 8;

    // ---- Ancient Library (has key) ----
    Room library("Ancient Library",
        "Dusty bookshelves stretch floor to ceiling.\n"
        "An iron key hangs on a hook by the door. A torch sits on the table.");
    library.exits["north"] = "Dim Corridor";
    library.items.push_back("iron key");
    library.items.push_back("torch");

    // ---- Stone Gate (locked — needs iron key) ----
    Room stoneGate("Stone Gate",
        "A massive iron gate blocks the eastern passage.\n"
        "It has a large keyhole. You'll need a key to proceed west.");
    stoneGate.exits["west"] = "Dim Corridor";
    stoneGate.exits["east"] = "Dragon's Lair";
    stoneGate.locked = true;   // player must have iron key

    // ---- Dragon's Lair (boss room) ----
    Room dragonsLair("Dragon's Lair",
        "The air is hot and reeks of sulfur. Scorched bones litter the floor.\n"
        "A massive dragon coils in the center, eyes locked on you!\n"
        "A passage leads north to the Treasury — if you can survive.");
    dragonsLair.exits["west"]  = "Stone Gate";
    dragonsLair.exits["north"] = "Treasury";
    dragonsLair.enemy       = "Dragon";
    dragonsLair.enemyHP     = 80;
    dragonsLair.enemyAttack = 20;

    // ---- Treasury (win condition) ----
    Room treasury("Treasury",
        "Gold coins and jewels overflow from countless chests.\n"
        "A shaft of light beams down from a hole in the ceiling — your escape!\n"
        "*** YOU WIN! Congratulations, adventurer! ***");

    // ---- Insert all rooms into the dungeon graph (unordered_map) ----
    rooms["Cave Entrance"]   = caveEntrance;
    rooms["Dim Corridor"]    = dimCorridor;
    rooms["Armory"]          = armory;
    rooms["Ancient Library"] = library;
    rooms["Stone Gate"]      = stoneGate;
    rooms["Dragon's Lair"]   = dragonsLair;
    rooms["Treasury"]        = treasury;
}

void Game::run() {
    printBanner();
    cmdLook();
    std::string line;
    while (!gameOver) {
        printSep();
        std::cout << "> ";
        if (!std::getline(std::cin, line)) break;
        if (!trim(line).empty()) processCommand(line);
    }
    if (won) std::cout << "\nThank you for playing!\n";
    else if (playerHP <= 0) std::cout << "\nYou have been slain. Game over.\n";
    else std::cout << "\nFarewell, adventurer.\n";
}

void Game::processCommand(const std::string& input) {
    std::istringstream stream(input);
    std::string verb, argument;
    stream >> verb;
    verb = toLower(verb);
    std::getline(stream, argument);
    argument = trim(argument);
    argument = toLower(argument);
    if (verb == "look" || verb == "l") cmdLook();
    else if (verb == "go" || verb == "move") cmdGo(argument);
    else if (verb == "north" || verb == "n") cmdGo("north");
    else if (verb == "south" || verb == "s") cmdGo("south");
    else if (verb == "east" || verb == "e") cmdGo("east");
    else if (verb == "west" || verb == "w") cmdGo("west");
    else if (verb == "up" || verb == "u") cmdGo("up");
    else if (verb == "down" || verb == "d") cmdGo("down");
    else if (verb == "take" || verb == "get" || verb == "pick") cmdTake(argument);
    else if (verb == "inventory" || verb == "inv" || verb == "i") cmdInventory();
    else if (verb == "use") cmdUse(argument);
    else if (verb == "attack" || verb == "fight" || verb == "a") cmdAttack();
    else if (verb == "undo" || verb == "back") cmdUndo();
    else if (verb == "stats" || verb == "status") cmdStats();
    else if (verb == "help" || verb == "h" || verb == "?") cmdHelp();
    else if (verb == "wait") cmdWait();
    else if (verb == "map") cmdMap();
    else if (verb == "rest") cmdRest();
    else if (verb == "compare") cmdCompare();
    else if (verb == "pathfinding") cmdPathfinding(argument);
    else if (verb == "quit" || verb == "exit" || verb == "q") gameOver = true;
    else std::cout << "Unknown command: '" << verb << "'. Type 'help' for a list of commands.\n";
}

void Game::cmdLook() {
    Room& room = rooms.at(currentRoom);
    room.visited = true;
    std::cout << "\n=== " << room.name << " ===\n" << room.description << '\n';
    if (procedural) std::cout << "Floor " << room.floor << " | Terrain cost: " << room.terrainCost << '\n';
    if (!room.items.empty()) {
        std::cout << "\nItems here:\n";
        for (const auto& item : room.items) std::cout << "  - " << item << '\n';
    }
    if (!room.enemy.empty() && room.enemyHP > 0)
        std::cout << "\n[!] " << room.enemy << " is here! (HP: " << room.enemyHP << ")\n";
    if (room.camp) std::cout << (room.rested ? "This camp has already been used.\n" : "A safe camp is here; rest once to restore your health.\n");
    std::cout << "\nExits: ";
    for (const auto* direction : directions)
        if (room.exits.count(direction)) std::cout << direction << "  ";
    std::cout << '\n';
}

bool Game::unlock(Room& room) {
    if (!room.locked) return true;
    if (!inventory.contains(room.requiredKey)) {
        std::cout << "The gate is locked. You need the " << room.requiredKey << " to open it.\n";
        return false;
    }
    std::cout << "You use the " << room.requiredKey << ". The gate swings open!\n";
    room.locked = false;
    return true;
}

void Game::cmdGo(const std::string& direction) {
    Room& room = rooms.at(currentRoom);
    if (direction.empty()) {
        std::cout << "Go where? Specify north, south, east, west, up, or down.\n";
        return;
    }
    auto edge = room.exits.find(direction);
    if (edge == room.exits.end()) {
        std::cout << "You can't go " << direction << " from here.\n";
        return;
    }
    if (!room.enemy.empty() && room.enemyHP > 0) {
        std::cout << "The " << room.enemy << " blocks your way! Defeat it before moving on.\n";
        return;
    }
    Room& destination = rooms.at(edge->second);
    if (!unlock(destination)) return;
    moveHistory.push(currentRoom);
    currentRoom = destination.name;
    ++turn;
    cmdLook();
    if (currentRoom == exitRoom) {
        won = true;
        gameOver = true;
    } else advanceEnemies();
}

void Game::cmdTake(const std::string& item) {
    if (item.empty()) { std::cout << "Take what? Specify an item name.\n"; return; }
    Room& room = rooms.at(currentRoom);
    for (auto it = room.items.begin(); it != room.items.end(); ++it) {
        if (toLower(*it) != item) continue;
        const std::string name = *it;
        inventory.add(name);
        std::cout << "You pick up the " << name << ".\n";
        int attack = name == "iron sword" ? 20 : name == "steel sword" ? 25 : name == "enchanted sword" ? 30 : 0;
        if (attack > playerAttack) {
            playerAttack = attack;
            hasWeapon = true;
            std::cout << "You equip the " << name << "! Attack increased to " << playerAttack << ".\n";
        }
        if (name == "leather armor") {
            armor = std::max(armor, 2);
            std::cout << "You equip leather armor. Incoming damage is reduced by 2.\n";
        }
        room.items.erase(it);
        return;
    }
    std::cout << "There is no '" << item << "' here.\n";
}

void Game::cmdInventory() {
    std::cout << "\nInventory:\n";
    inventory.print();
}

void Game::cmdUse(const std::string& item) {
    if (item.empty()) { std::cout << "Use what?\n"; return; }
    if (!inventory.contains(item)) { std::cout << "You don't have '" << item << "' in your inventory.\n"; return; }
    if (item == "health potion" || item == "greater health potion") {
        int before = playerHP;
        playerHP = std::min(100, playerHP + (item == "health potion" ? 40 : 70));
        inventory.remove(item);
        std::cout << "You drink the " << item << ". HP: " << before << " -> " << playerHP << ".\n";
    } else if (item == "torch") std::cout << "You hold the torch aloft. The shadows retreat slightly.\n";
    else if (item.find("key") != std::string::npos) std::cout << "This key opens its matching Stone Gate automatically when you enter.\n";
    else if (item.find("sword") != std::string::npos || item == "leather armor") std::cout << "Your best equipment is already equipped.\n";
    else std::cout << "You can't figure out how to use that here.\n";
}

void Game::cmdAttack() {
    Room& room = rooms.at(currentRoom);
    if (room.enemy.empty() || room.enemyHP <= 0) { std::cout << "There is nothing to attack here.\n"; return; }
    room.enemyHP = std::max(0, room.enemyHP - playerAttack);
    std::cout << "You strike the " << room.enemy << " for " << playerAttack << " damage!";
    if (room.enemyHP == 0) {
        std::cout << "\nThe " << room.enemy << " collapses! The path is clear.\n";
        room.enemy.clear();
        room.enemyAttack = 0;
        room.enemyBehavior = "stationary";
        return;
    }
    std::cout << " (HP: " << room.enemyHP << ")\n";
    int damage = std::max(1, room.enemyAttack - armor);
    playerHP = std::max(0, playerHP - damage);
    std::cout << "The " << room.enemy << " hits you for " << damage << " damage! (Your HP: " << playerHP << ")\n";
    if (playerHP == 0) { gameOver = true; std::cout << "\nYou collapse to the ground...\n"; }
}

void Game::cmdUndo() {
    if (moveHistory.empty()) { std::cout << "Nothing to undo - you haven't moved yet.\n"; return; }
    const Room& room = rooms.at(currentRoom);
    if (!room.enemy.empty() && room.enemyHP > 0) {
        std::cout << "The " << room.enemy << " blocks your way! Defeat it before moving on.\n";
        return;
    }
    const std::string previous = moveHistory.top();
    bool connected = false;
    for (const auto& exit : room.exits) if (exit.second == previous) connected = true;
    if (!connected) { std::cout << "The previous route is no longer available.\n"; return; }
    if (!unlock(rooms.at(previous))) return;
    moveHistory.pop();
    currentRoom = previous;
    ++turn;
    std::cout << "You backtrack to " << currentRoom << ".\n";
    cmdLook();
    advanceEnemies();
}

void Game::advanceEnemies() {
    if (!procedural) return;
    std::vector<std::string> sources;
    for (const auto& entry : rooms)
        if (!entry.second.enemy.empty() && entry.second.enemyHP > 0 &&
            entry.second.enemyBehavior != "stationary") sources.push_back(entry.first);
    std::sort(sources.begin(), sources.end());
    const int playerFloor = rooms.at(currentRoom).floor;
    for (const auto& source : sources) {
        Room& from = rooms.at(source);
        if (from.enemy.empty() || from.enemyHP <= 0 || from.floor != playerFloor || source == currentRoom) continue;
        std::string next;
        if (from.enemyBehavior == "pursue") {
            // Treat other living enemies as obstacles, so a loop can provide
            // a detour instead of leaving a pursuer stuck behind a guard.
            std::unordered_map<std::string, Room> walkable;
            for (const auto& entry : rooms)
                if (entry.second.floor == playerFloor) walkable.emplace(entry);
            for (auto& entry : walkable) {
                for (auto edge = entry.second.exits.begin(); edge != entry.second.exits.end();) {
                    auto destination = walkable.find(edge->second);
                    const bool occupied = destination != walkable.end() &&
                        !destination->second.enemy.empty() && destination->second.enemyHP > 0;
                    if (destination == walkable.end() ||
                        (occupied && edge->second != source && edge->second != currentRoom))
                        edge = entry.second.exits.erase(edge);
                    else ++edge;
                }
            }
            const auto route = searchAlgorithm == "dijkstra"
                ? dijkstraSearch(walkable, source, currentRoom) : breadthFirstSearch(walkable, source, currentRoom);
            if (route.path.size() >= 2) next = route.path[1];
        } else if (from.enemyBehavior == "patrol") {
            std::vector<std::string> choices;
            for (const auto* direction : directions) {
                auto exit = from.exits.find(direction);
                if (exit == from.exits.end()) continue;
                const Room& candidate = rooms.at(exit->second);
                if (candidate.floor == from.floor && !candidate.locked &&
                    (candidate.enemy.empty() || candidate.enemyHP <= 0)) choices.push_back(candidate.name);
            }
            if (!choices.empty()) next = choices[static_cast<std::size_t>(turn % choices.size())];
        }
        if (next.empty()) continue;
        Room& destination = rooms.at(next);
        if (destination.floor != from.floor || destination.locked ||
            (!destination.enemy.empty() && destination.enemyHP > 0)) continue;
        std::string enemy = from.enemy;
        destination.enemy = from.enemy;
        destination.enemyHP = from.enemyHP;
        destination.enemyAttack = from.enemyAttack;
        destination.enemyBehavior = from.enemyBehavior;
        from.enemy.clear();
        from.enemyHP = 0;
        from.enemyAttack = 0;
        from.enemyBehavior = "stationary";
        if (next == currentRoom)
            std::cout << "\nThe " << enemy << " follows you into the room! Defeat it before moving on.\n";
    }
}

void Game::cmdWait() {
    std::cout << "You wait and listen to the dungeon.\n";
    ++turn;
    advanceEnemies();
}

void Game::cmdRest() {
    Room& room = rooms.at(currentRoom);
    if (!room.camp) { std::cout << "You can rest only at a camp.\n"; return; }
    if (!room.enemy.empty() && room.enemyHP > 0) { std::cout << "Defeat the enemy before resting.\n"; return; }
    if (room.rested) { std::cout << "This camp has already been used.\n"; return; }
    if (playerHP == 100) { std::cout << "You are already at full health.\n"; return; }
    room.rested = true;
    playerHP = 100;
    std::cout << "You rest at the camp. HP restored to 100.\n";
}

void Game::cmdStats() {
    std::cout << "\n--- Player Stats ---\n  HP:     " << playerHP << " / 100\n  Attack: " << playerAttack;
    if (hasWeapon) std::cout << "  (weapon equipped)";
    std::cout << "\n  Armor: " << armor << "\n  Floor: " << rooms.at(currentRoom).floor
              << "\n  Movement turns: " << turn << "\n  Pathfinding: " << searchAlgorithm << '\n';
}

void Game::cmdMap() const {
    std::vector<std::string> known;
    for (const auto& entry : rooms) if (entry.second.visited) known.push_back(entry.first);
    std::sort(known.begin(), known.end(), [&](const std::string& a, const std::string& b) {
        if (rooms.at(a).floor != rooms.at(b).floor) return rooms.at(a).floor < rooms.at(b).floor;
        return a < b;
    });
    std::cout << "\n--- Discovered-room map (" << known.size() << '/' << rooms.size() << ") ---\n";
    for (const auto& name : known) {
        const Room& room = rooms.at(name);
        std::cout << (name == currentRoom ? "* " : "  ") << "[Floor " << room.floor << "] " << name << '\n';
        for (const auto* direction : directions) {
            auto edge = room.exits.find(direction);
            if (edge == room.exits.end()) continue;
            const Room& destination = rooms.at(edge->second);
            std::cout << "    " << direction << " -> " << (destination.visited ? destination.name : "?");
            if (destination.locked) std::cout << " [locked]";
            std::cout << '\n';
        }
    }
    std::cout << "* marks your current room. ? marks an unexplored passage.\n";
}

void Game::cmdCompare() const {
    auto timed = [&](const char* name, bool dijkstra) {
        auto start = std::chrono::steady_clock::now();
        auto route = dijkstra ? dijkstraSearch(rooms, currentRoom, exitRoom, false)
                              : breadthFirstSearch(rooms, currentRoom, exitRoom, false);
        double elapsed = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
        std::cout << name << ": ";
        if (route.path.empty()) std::cout << "no route\n";
        else std::cout << route.path.size() - 1 << " edges, cost " << route.totalCost
                       << ", " << route.verticesExplored << " rooms explored, " << elapsed << " us\n";
    };
    std::cout << "\nRoutes from here to the final Treasury, assuming all gates are open:\n";
    timed("BFS", false);
    timed("Dijkstra", true);
    std::cout << "BFS minimizes edge count; Dijkstra minimizes terrain cost.\n";
}

void Game::cmdPathfinding(const std::string& algorithm) {
    if (algorithm.empty()) { std::cout << "Enemy pathfinding: " << searchAlgorithm << '\n'; return; }
    if (algorithm != "bfs" && algorithm != "dijkstra") { std::cout << "Choose pathfinding bfs or pathfinding dijkstra.\n"; return; }
    searchAlgorithm = algorithm;
    std::cout << "Enemy pathfinding set to " << searchAlgorithm << ".\n";
}

void Game::cmdHelp() {
    std::cout << "\n--- Commands ---\n"
              << "  look / l                   - Describe the room\n"
              << "  go [direction] / n/s/e/w/u/d - Move through a passage or stairs\n"
              << "  take [item]                - Pick up an item; equip upgrades automatically\n"
              << "  inventory / inv / i        - Show inventory\n"
              << "  use [item]                 - Drink a potion or inspect an item\n"
              << "  attack / fight / a         - Fight the enemy in this room\n"
              << "  undo / back                - Backtrack one move (blocked during combat)\n"
              << "  wait                       - Let roaming enemies move one step\n"
              << "  rest                       - Restore health once per safe camp\n"
              << "  map                        - Show discovered rooms and passages\n"
              << "  stats                      - Show health, equipment, floor, and turn count\n"
              << "  pathfinding [bfs|dijkstra]  - Choose enemy route algorithm\n"
              << "  compare                    - Compare routes to the final Treasury\n"
              << "  help / h / ?               - Show commands\n"
              << "  quit / q                   - Leave the game\n";
    if (procedural)
        std::cout << "Roaming enemies move after successful moves, undo, or wait.\n"
                  << "Looking, taking items, using items, and combat do not advance pursuit.\n"
                  << "Terrain costs influence Dijkstra route choice; each enemy moves one edge per turn.\n";
}

std::string Game::toLower(const std::string& text) const {
    std::string result = text;
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return result;
}

void Game::printBanner() const {
    std::cout << "============================================\n       Text Adventure\n"
              << "       A Graph Algorithm Adventure\n============================================\n"
              << "Type 'help' for commands.\n";
    if (procedural)
        std::cout << "Dungeon seed: " << dungeonSeed << " | Generator: " << generationAlgorithm
                  << " | Enemy paths: " << searchAlgorithm << '\n'
                  << "Take the sword before exploring. Find each floor's key, defeat its dragon, and escape.\n";
}

void Game::printSep() const { std::cout << "--------------------------------------------\n"; }
