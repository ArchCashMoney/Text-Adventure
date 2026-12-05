#include "Game.h"
#include "DungeonGenerator.h"
#include <algorithm>
#include <charconv>
#include <iostream>
#include <random>
#include <stdexcept>
#include <vector>

namespace {
template <typename T>
T parseNumber(const std::string& value, const std::string& option) {
    T number{};
    auto result = std::from_chars(value.data(), value.data() + value.size(), number);
    if (result.ec != std::errc{} || result.ptr != value.data() + value.size())
        throw std::invalid_argument("Invalid numeric value for " + option + ": " + value);
    return number;
}

std::string quote(const std::string& value) {
    std::string result = "\"";
    for (char ch : value) {
        if (ch == '"' || ch == '\\') result += '\\';
        if (ch == '\n') result += "\\n";
        else result += ch;
    }
    return result + '"';
}

void inspect(const GeneratedDungeon& dungeon, const GenerationOptions& options,
             const std::string& search) {
    std::cout << "{\"seed\":" << dungeon.seed
              << ",\"generator\":" << quote(options.algorithm == GenerationAlgorithm::Prim ? "prim" : "dfs")
              << ",\"pathfinding\":" << quote(search)
              << ",\"weighted\":" << (options.weighted ? "true" : "false")
              << ",\"floors\":" << options.floors
              << ",\"start\":" << quote(dungeon.startRoom)
              << ",\"exit\":" << quote(dungeon.exitRoom) << ",\"rooms\":[";
    std::vector<std::string> names;
    for (const auto& entry : dungeon.rooms) names.push_back(entry.first);
    std::sort(names.begin(), names.end());
    bool firstRoom = true;
    for (const auto& name : names) {
        if (!firstRoom) std::cout << ',';
        firstRoom = false;
        const Room& room = dungeon.rooms.at(name);
        std::cout << "{\"name\":" << quote(room.name)
                  << ",\"floor\":" << room.floor
                  << ",\"terrain_cost\":" << room.terrainCost
                  << ",\"required_key\":" << quote(room.requiredKey)
                  << ",\"enemy_behavior\":" << quote(room.enemyBehavior)
                  << ",\"camp\":" << (room.camp ? "true" : "false")
                  << ",\"rested\":" << (room.rested ? "true" : "false")
                  << ",\"locked\":" << (room.locked ? "true" : "false")
                  << ",\"enemy\":" << quote(room.enemy)
                  << ",\"enemy_hp\":" << room.enemyHP
                  << ",\"enemy_attack\":" << room.enemyAttack << ",\"items\":[";
        for (std::size_t i = 0; i < room.items.size(); ++i) {
            if (i) std::cout << ',';
            std::cout << quote(room.items[i]);
        }
        std::cout << "],\"exits\":{";
        bool firstExit = true;
        for (const auto& direction : {"north", "east", "south", "west", "up", "down"}) {
            auto found = room.exits.find(direction);
            if (found == room.exits.end()) continue;
            if (!firstExit) std::cout << ',';
            firstExit = false;
            std::cout << quote(direction) << ':' << quote(found->second);
        }
        std::cout << "}}";
    }
    std::cout << "]}\n";
}

void help() {
    std::cout << "Usage: dungeon [options]\n"
              << "  --seed UINT32              Reproduce a generated layout\n"
              << "  --width 2..40 --height 2..40 Set grid size (default 5x5)\n"
              << "  --generator dfs|prim       Select randomized generation (default dfs)\n"
              << "  --pathfinding bfs|dijkstra  Select enemy route search (default bfs)\n"
              << "  --weighted                 Add terrain costs from 1 to 4\n"
              << "  --loops 0..50              Percentage of extra passages (default 0)\n"
              << "  --floors 1..5              Add floors with individual keys and bosses\n"
              << "  --difficulty easy|normal|hard  Set enemy strength (default normal)\n"
              << "  --patrol                   Add patrolling Sentinels\n"
              << "  --inspect                  Print generated graph JSON and exit\n"
              << "  --classic                  Play the original fixed seven-room map\n"
              << "In game: help, map, compare, rest, and normal adventure commands.\n";
}
}

int main(int argc, char* argv[]) {
    try {
        int width = 5, height = 5;
        std::uint32_t seed = 0;
        bool hasSeed = false, classic = false, inspectOnly = false;
        bool advancedWorldOption = false;
        GenerationOptions options;
        std::string search = "bfs";
        for (int i = 1; i < argc; ++i) {
            std::string option = argv[i];
            if (option == "--help") { help(); return 0; }
            if (option == "--classic") { classic = true; continue; }
            if (option == "--inspect") { inspectOnly = true; continue; }
            if (option == "--weighted") { options.weighted = true; advancedWorldOption = true; continue; }
            if (option == "--patrol") { options.patrolEnemies = true; advancedWorldOption = true; continue; }
            if (option != "--seed" && option != "--width" && option != "--height" &&
                option != "--generator" && option != "--pathfinding" && option != "--loops" &&
                option != "--floors" && option != "--difficulty")
                throw std::invalid_argument("Unknown option: " + option);
            if (++i == argc) throw std::invalid_argument("Missing value for " + option);
            std::string value = argv[i];
            if (option == "--seed") { seed = parseNumber<std::uint32_t>(value, option); hasSeed = true; }
            else if (option == "--width") width = parseNumber<int>(value, option);
            else if (option == "--height") height = parseNumber<int>(value, option);
            else {
                advancedWorldOption = true;
                if (option == "--generator") {
                    if (value != "dfs" && value != "prim") throw std::invalid_argument("Generator must be dfs or prim.");
                    options.algorithm = value == "prim" ? GenerationAlgorithm::Prim : GenerationAlgorithm::DepthFirst;
                } else if (option == "--pathfinding") {
                    if (value != "bfs" && value != "dijkstra") throw std::invalid_argument("Pathfinding must be bfs or dijkstra.");
                    search = value;
                } else if (option == "--floors") options.floors = parseNumber<int>(value, option);
                else if (option == "--loops") options.extraConnections = parseNumber<int>(value, option);
                else if (option == "--difficulty") {
                    if (value != "easy" && value != "normal" && value != "hard")
                        throw std::invalid_argument("Difficulty must be easy, normal, or hard.");
                    options.difficulty = value == "easy" ? 0 : value == "hard" ? 2 : 1;
                }
            }
        }
        if (width < 2 || height < 2 || width > 40 || height > 40)
            throw std::invalid_argument("Width and height must each be between 2 and 40.");
        if (options.floors < 1 || options.floors > 5)
            throw std::invalid_argument("Floors must be between 1 and 5.");
        if (options.extraConnections < 0 || options.extraConnections > 50)
            throw std::invalid_argument("Loops must be between 0 and 50 percent.");
        if (classic && (inspectOnly || advancedWorldOption))
            throw std::invalid_argument("Classic mode uses its original map; omit generated-world options and --inspect.");
        if (!hasSeed) seed = std::random_device{}();
        if (inspectOnly) inspect(generateDungeon(width, height, seed, options), options, search);
        else { Game game(seed, width, height, classic, options, search); game.run(); }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << "\nUse --help for usage.\n";
        return 2;
    }
}
