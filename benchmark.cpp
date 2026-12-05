#include "DungeonGenerator.h"
#include "Pathfinding.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <exception>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace {
constexpr int generationRepetitions = 5;
constexpr int searchRepetitions = 10;
constexpr int loopPercentage = 30;
volatile std::size_t resultChecksum = 0;

using SearchFunction = SearchResult (*)(
    const std::unordered_map<std::string, Room>&,
    const std::string&, const std::string&, bool);

std::size_t edgeCount(const GeneratedDungeon& dungeon) {
    // Generated passages are reciprocal. Count each undirected passage once;
    // rooms counts vertices and edges counts passages, including the boss chain.
    std::size_t directedEdges = 0;
    for (const auto& entry : dungeon.rooms) {
        for (const auto& edge : entry.second.exits) {
            const auto destination = dungeon.rooms.find(edge.second);
            if (destination == dungeon.rooms.end())
                throw std::runtime_error("generated edge has a missing destination");
            bool reciprocal = false;
            for (const auto& reverse : destination->second.exits)
                if (reverse.second == entry.first) reciprocal = true;
            if (!reciprocal)
                throw std::runtime_error("generated edge lacks a reciprocal passage");
            ++directedEdges;
        }
    }
    if (directedEdges % 2 != 0)
        throw std::runtime_error("odd reciprocal edge count");
    return directedEdges / 2;
}

void validatePath(const GeneratedDungeon& dungeon, const SearchResult& result,
                  const std::string& algorithm) {
    if (result.path.empty() || result.path.front() != dungeon.startRoom ||
        result.path.back() != dungeon.exitRoom)
        throw std::runtime_error(algorithm + " did not reach the exit");

    int actualCost = 0;
    for (std::size_t i = 1; i < result.path.size(); ++i) {
        const auto room = dungeon.rooms.find(result.path[i - 1]);
        const auto next = dungeon.rooms.find(result.path[i]);
        if (room == dungeon.rooms.end() || next == dungeon.rooms.end())
            throw std::runtime_error(algorithm + " returned a missing room");
        bool connected = false;
        for (const auto& exit : room->second.exits)
            if (exit.second == result.path[i]) connected = true;
        if (!connected)
            throw std::runtime_error(algorithm + " returned a nonexistent edge");
        const int cost = next->second.terrainCost;
        if (cost <= 0 || actualCost > std::numeric_limits<int>::max() - cost)
            throw std::runtime_error("invalid benchmark path cost");
        actualCost += cost;
    }
    if (actualCost != result.totalCost)
        throw std::runtime_error(algorithm + " returned an incorrect terrain cost");
    if (result.verticesExplored > dungeon.rooms.size())
        throw std::runtime_error(algorithm + " explored a room more than once");
}

double averageGenerationNanoseconds(int width, int height, std::uint32_t seed,
                                   const GenerationOptions& options) {
    double elapsed = 0;
    for (int repeat = 0; repeat < generationRepetitions; ++repeat) {
        const auto begin = std::chrono::steady_clock::now();
        const auto generated = generateDungeon(width, height, seed, options);
        const auto end = std::chrono::steady_clock::now();
        elapsed += std::chrono::duration<double, std::nano>(end - begin).count();
        // Consume the returned value outside the timed interval. Destruction is
        // excluded; generation includes constructing topology and room content.
        resultChecksum += generated.rooms.size();
    }
    return elapsed / generationRepetitions;
}

double averageSearchNanoseconds(const GeneratedDungeon& dungeon,
                                SearchFunction search) {
    const auto begin = std::chrono::steady_clock::now();
    for (int repeat = 0; repeat < searchRepetitions; ++repeat) {
        // Ignore locks to compare both searches on the same fully opened graph.
        const auto result = search(dungeon.rooms, dungeon.startRoom,
                                   dungeon.exitRoom, false);
        resultChecksum += result.path.size() + result.verticesExplored +
                          static_cast<std::size_t>(result.totalCost);
    }
    const auto end = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::nano>(end - begin).count() /
           searchRepetitions;
}

const char* algorithmName(GenerationAlgorithm algorithm) {
    return algorithm == GenerationAlgorithm::DepthFirst ? "dfs" : "prim";
}
} // namespace

int main() {
    try {
        std::cout << "generator,weighted,width,height,seed,rooms,edges,"
                     "generation_avg_ns,bfs_path_edges,dijkstra_path_edges,"
                     "bfs_cost,dijkstra_cost,bfs_explored,dijkstra_explored,"
                     "bfs_avg_ns,dijkstra_avg_ns\n";
        std::cout << std::fixed << std::setprecision(1);

        // 2 generators x 2 cost modes x 4 sizes x 8 seeds = 128 layouts.
        // Both cost modes add 30% of eligible missing passages. This supplies
        // alternative routes for weighted comparisons instead of unique tree
        // paths. The exact edge count is reported rather than assumed.
        for (const auto algorithm : {GenerationAlgorithm::DepthFirst,
                                     GenerationAlgorithm::Prim}) {
            for (const bool weighted : {false, true}) {
                for (const int size : std::array<int, 4>{5, 10, 20, 40}) {
                    for (std::uint32_t seed = 0; seed < 8; ++seed) {
                        GenerationOptions options;
                        options.algorithm = algorithm;
                        options.weighted = weighted;
                        options.extraConnections = loopPercentage;
                        const auto dungeon = generateDungeon(size, size, seed, options);
                        if (dungeon.rooms.size() !=
                            static_cast<std::size_t>(size * size + 2))
                            throw std::runtime_error("unexpected generated room count");
                        const std::size_t edges = edgeCount(dungeon);
                        if (edges < dungeon.rooms.size())
                            throw std::runtime_error("loop benchmark lacks an alternate route");

                        // Each search receives the identical graph, costs, and
                        // endpoints. Paths count edges; costs exclude the start.
                        const auto bfs = breadthFirstSearch(
                            dungeon.rooms, dungeon.startRoom, dungeon.exitRoom, false);
                        const auto dijkstra = dijkstraSearch(
                            dungeon.rooms, dungeon.startRoom, dungeon.exitRoom, false);
                        validatePath(dungeon, bfs, "BFS");
                        validatePath(dungeon, dijkstra, "Dijkstra");
                        if (!weighted && (bfs.path.size() != dijkstra.path.size() ||
                                          bfs.totalCost != dijkstra.totalCost))
                            throw std::runtime_error("unit-cost shortest paths disagree");
                        if (dijkstra.totalCost > bfs.totalCost)
                            throw std::runtime_error("Dijkstra missed a cheaper route");
                        if (bfs.path.size() > dijkstra.path.size())
                            throw std::runtime_error("BFS missed a shorter edge-count route");

                        const double generationTime = averageGenerationNanoseconds(
                            size, size, seed, options);
                        double bfsTime = 0;
                        double dijkstraTime = 0;
                        // Alternate timed search order to reduce a consistent
                        // first-search effect. Untimed validation warms both.
                        if (seed % 2 == 0) {
                            bfsTime = averageSearchNanoseconds(dungeon, breadthFirstSearch);
                            dijkstraTime = averageSearchNanoseconds(dungeon, dijkstraSearch);
                        } else {
                            dijkstraTime = averageSearchNanoseconds(dungeon, dijkstraSearch);
                            bfsTime = averageSearchNanoseconds(dungeon, breadthFirstSearch);
                        }

                        std::cout << algorithmName(algorithm) << ',' << (weighted ? 1 : 0)
                                  << ',' << size << ',' << size << ',' << seed << ','
                                  << dungeon.rooms.size() << ',' << edges << ','
                                  << generationTime << ',' << bfs.path.size() - 1 << ','
                                  << dijkstra.path.size() - 1 << ',' << bfs.totalCost << ','
                                  << dijkstra.totalCost << ',' << bfs.verticesExplored << ','
                                  << dijkstra.verticesExplored << ',' << bfsTime << ','
                                  << dijkstraTime << '\n';
                    }
                }
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "Benchmark failed: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
