#include "Pathfinding.h"

#include <algorithm>
#include <array>
#include <limits>
#include <queue>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace {

using RoomGraph = std::unordered_map<std::string, Room>;
using Parents = std::unordered_map<std::string, std::string>;

void validateTerrain(const RoomGraph& rooms) {
    for (const auto& entry : rooms) {
        if (entry.second.terrainCost <= 0)
            throw std::invalid_argument("Room terrain cost must be positive: " + entry.first);
    }
}

int pathCost(const RoomGraph& rooms, const std::vector<std::string>& path) {
    int total = 0;
    for (std::size_t i = 1; i < path.size(); ++i) {
        const int cost = rooms.at(path[i]).terrainCost;
        if (total > std::numeric_limits<int>::max() - cost)
            throw std::overflow_error("Path terrain cost exceeds the int range");
        total += cost;
    }
    return total;
}

std::vector<std::string> neighbors(
    const RoomGraph& rooms, const std::string& current, bool respectLocks) {
    static const std::array<const char*, 6> directions = {
        "north", "east", "south", "west", "up", "down"
    };

    std::vector<std::string> result;
    const auto room = rooms.find(current);
    if (room == rooms.end()) return result;

    for (const char* direction : directions) {
        const auto exit = room->second.exits.find(direction);
        if (exit == room->second.exits.end()) continue;
        const auto destination = rooms.find(exit->second);
        if (destination == rooms.end()) continue;
        if (respectLocks && destination->second.locked) continue;
        result.push_back(destination->first);
    }
    return result;
}

std::vector<std::string> reconstruct(
    const Parents& parents, const std::string& start,
    const std::string& target) {
    std::vector<std::string> path;
    std::string current = target;
    while (current != start) {
        path.push_back(current);
        const auto parent = parents.find(current);
        if (parent == parents.end()) return {};
        current = parent->second;
    }
    path.push_back(start);
    std::reverse(path.begin(), path.end());
    return path;
}

} // namespace

SearchResult breadthFirstSearch(
    const RoomGraph& rooms, const std::string& start,
    const std::string& target, bool respectLocks) {
    SearchResult result;
    if (rooms.find(start) == rooms.end() ||
        rooms.find(target) == rooms.end()) return result;
    validateTerrain(rooms);

    std::queue<std::string> frontier;
    std::unordered_set<std::string> discovered;
    Parents parents;
    discovered.insert(start);
    frontier.push(start);

    while (!frontier.empty()) {
        const std::string current = frontier.front();
        frontier.pop();
        ++result.verticesExplored;
        if (current == target) {
            result.path = reconstruct(parents, start, target);
            result.totalCost = pathCost(rooms, result.path);
            return result;
        }

        for (const auto& next : neighbors(rooms, current, respectLocks)) {
            if (!discovered.insert(next).second) continue;
            parents.emplace(next, current);
            frontier.push(next);
        }
    }
    return result;
}

SearchResult dijkstraSearch(
    const RoomGraph& rooms, const std::string& start,
    const std::string& target, bool respectLocks) {
    SearchResult result;
    if (rooms.find(start) == rooms.end() ||
        rooms.find(target) == rooms.end()) return result;
    validateTerrain(rooms);

    struct FrontierEntry {
        std::size_t distance;
        std::size_t discoveryOrder;
        std::string room;
    };
    struct LaterEntry {
        bool operator()(const FrontierEntry& left,
                        const FrontierEntry& right) const {
            if (left.distance != right.distance)
                return left.distance > right.distance;
            return left.discoveryOrder > right.discoveryOrder;
        }
    };

    std::priority_queue<FrontierEntry, std::vector<FrontierEntry>, LaterEntry>
        frontier;
    std::unordered_map<std::string, std::size_t> distances;
    std::unordered_set<std::string> settled;
    Parents parents;
    std::size_t discoveryOrder = 0;
    distances.emplace(start, 0);
    frontier.push({0, discoveryOrder++, start});

    while (!frontier.empty()) {
        const FrontierEntry current = frontier.top();
        frontier.pop();
        const auto best = distances.find(current.room);
        if (best == distances.end() || current.distance != best->second)
            continue;
        if (!settled.insert(current.room).second) continue;
        ++result.verticesExplored;

        if (current.room == target) {
            result.path = reconstruct(parents, start, target);
            result.totalCost = pathCost(rooms, result.path);
            return result;
        }

        for (const auto& next : neighbors(rooms, current.room, respectLocks)) {
            if (settled.find(next) != settled.end()) continue;
            const std::size_t cost = static_cast<std::size_t>(rooms.at(next).terrainCost);
            if (current.distance > std::numeric_limits<std::size_t>::max() - cost)
                throw std::overflow_error("Search distance exceeds the size_t range");
            const std::size_t alternative = current.distance + cost;
            const auto previous = distances.find(next);
            if (previous != distances.end() && alternative >= previous->second)
                continue;
            distances[next] = alternative;
            parents[next] = current.room;
            frontier.push({alternative, discoveryOrder++, next});
        }
    }
    return result;
}
