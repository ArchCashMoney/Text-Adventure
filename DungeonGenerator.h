#pragma once

#include "Room.h"
#include <cstdint>
#include <string>
#include <unordered_map>

enum class GenerationAlgorithm { DepthFirst, Prim };

struct GenerationOptions {
    GenerationAlgorithm algorithm = GenerationAlgorithm::DepthFirst;
    bool weighted = false;
    int extraConnections = 0; // Percentage of eligible missing grid edges [0, 50].
    int floors = 1;           // Connected floors [1, 5].
    int difficulty = 1;       // 0: easy, 1: normal, 2: hard.
    bool patrolEnemies = false;
};

struct GeneratedDungeon {
    std::unordered_map<std::string, Room> rooms;
    std::string startRoom;
    std::string exitRoom;
    std::uint32_t seed;
};

// Randomized DFS or Prim over rectangular grids, each followed by a gated
// boss/exit chain. Width and height must each be in [2, 40]. Invalid options
// throw invalid_argument. A seed reproduces a layout with the same options
// and standard-library implementation. Default options preserve the original
// single-floor DFS generation.
GeneratedDungeon generateDungeon(int width, int height, std::uint32_t seed,
                                 const GenerationOptions& options = {});
