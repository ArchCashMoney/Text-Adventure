#pragma once

#include "Room.h"
#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

struct SearchResult {
    std::vector<std::string> path;
    std::size_t verticesExplored = 0;
    int totalCost = 0;
};

// Paths include both endpoints. An empty path means an endpoint is unknown or
// the target is unreachable. verticesExplored counts rooms removed from the
// search frontier for examination, including the target when it is reached.
// Locked destinations are excluded when respectLocks is true; a caller already
// inside a locked starting room may still leave it.
// BFS minimizes the number of edges. totalCost sums terrainCost for the entered
// rooms in that route; the starting room costs zero. Known-endpoint searches
// reject any nonpositive terrainCost with std::invalid_argument. A resulting
// route cost that cannot fit in int throws std::overflow_error.
SearchResult breadthFirstSearch(
    const std::unordered_map<std::string, Room>& rooms,
    const std::string& start,
    const std::string& target,
    bool respectLocks = true);

// Dijkstra minimizes the sum of destination terrain costs. Discovery order
// breaks equal-cost ties. Both searches consider exits in north, east, south,
// west, up, down order and ignore exits pointing to missing rooms.
SearchResult dijkstraSearch(
    const std::unordered_map<std::string, Room>& rooms,
    const std::string& start,
    const std::string& target,
    bool respectLocks = true);
