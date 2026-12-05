#include "../Pathfinding.h"

#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

using Graph = std::unordered_map<std::string, Room>;
using Search = SearchResult (*)(const Graph&, const std::string&,
                                const std::string&, bool);

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

void addRoom(Graph& rooms, const std::string& name, bool locked = false) {
    Room room(name, "Test room " + name);
    room.locked = locked;
    rooms.emplace(name, room);
}

bool sameRoom(const Room& left, const Room& right) {
    return left.name == right.name && left.description == right.description &&
        left.exits == right.exits && left.items == right.items &&
        left.enemy == right.enemy && left.enemyHP == right.enemyHP &&
        left.enemyAttack == right.enemyAttack && left.locked == right.locked &&
        left.visited == right.visited && left.terrainCost == right.terrainCost &&
        left.floor == right.floor && left.requiredKey == right.requiredKey &&
        left.enemyBehavior == right.enemyBehavior && left.camp == right.camp &&
        left.rested == right.rested;
}

bool sameGraph(const Graph& left, const Graph& right) {
    if (left.size() != right.size()) return false;
    for (const auto& entry : left) {
        const auto other = right.find(entry.first);
        if (other == right.end() || !sameRoom(entry.second, other->second))
            return false;
    }
    return true;
}

void expectPath(Search search, const Graph& rooms, const std::string& start,
                const std::string& target,
                const std::vector<std::string>& expected,
                bool respectLocks = true) {
    const Graph before = rooms;
    const SearchResult result = search(rooms, start, target, respectLocks);
    require(result.path == expected, "Unexpected path from " + start + " to " + target);
    require(result.verticesExplored <= rooms.size(),
            "A vertex was explored more than once");
    require(sameGraph(rooms, before), "Search modified the room graph");
    int expectedCost = 0;
    for (std::size_t i = 1; i < expected.size(); ++i)
        expectedCost += rooms.at(expected[i]).terrainCost;
    require(result.totalCost == expectedCost, "Search returned the wrong route terrain cost");
    if (!expected.empty())
        require(result.verticesExplored > 0, "Successful search explored no rooms");
}

void testEndpoints(Search search) {
    Graph graph;
    expectPath(search, graph, "missing", "missing", {});
    require(search(graph, "missing", "missing", true).verticesExplored == 0,
            "Unknown endpoints must explore zero rooms");

    addRoom(graph, "A");
    addRoom(graph, "B");
    expectPath(search, graph, "A", "A", {"A"});
    require(search(graph, "A", "A", true).verticesExplored == 1,
            "Equal endpoints should examine their single room");
    expectPath(search, graph, "A", "B", {});
    require(search(graph, "A", "B", true).verticesExplored == 1,
            "Disconnected target should examine only the reachable component");
    expectPath(search, graph, "unknown", "B", {});
    expectPath(search, graph, "A", "unknown", {});
    require(search(graph, "unknown", "B", true).verticesExplored == 0,
            "Missing start must not begin a search");
    require(search(graph, "A", "unknown", true).verticesExplored == 0,
            "Missing target must not begin a search");

    // Malformed exits must be ignored rather than creating rooms.
    graph.at("A").exits["north"] = "nonexistent";
    graph.at("A").exits["east"] = "B";
    graph.at("A").exits["south"] = "A";
    expectPath(search, graph, "A", "B", {"A", "B"});
}

void testShortestRouteAndCycles(Search search) {
    Graph graph;
    for (const auto& name : {"S", "A", "B", "C", "X", "T"})
        addRoom(graph, name);

    // The north branch is discovered first but takes four edges to the target.
    // The east branch takes two. Back edges and a self loop exercise cycles.
    graph.at("S").exits = {{"east", "X"}, {"north", "A"}};
    graph.at("A").exits = {{"east", "B"}, {"south", "S"}};
    graph.at("B").exits = {{"east", "C"}, {"west", "A"}};
    graph.at("C").exits = {{"south", "T"}, {"west", "B"}};
    graph.at("X").exits = {{"south", "T"}, {"west", "S"}};
    graph.at("T").exits = {{"north", "X"}, {"south", "T"}};
    graph.at("B").items = {"iron key"};
    graph.at("C").enemy = "Goblin";
    graph.at("C").enemyHP = 30;
    graph.at("C").enemyAttack = 8;
    graph.at("C").visited = true;

    expectPath(search, graph, "S", "T", {"S", "X", "T"});
    expectPath(search, graph, "S", "C", {"S", "A", "B", "C"});
}

void testLocks(Search search) {
    Graph graph;
    for (const auto& name : {"S", "L", "A", "B", "T"})
        addRoom(graph, name);
    graph.at("L").locked = true;
    graph.at("S").exits = {{"north", "L"}, {"east", "A"}};
    graph.at("L").exits = {{"east", "T"}, {"south", "S"}};
    graph.at("A").exits = {{"south", "B"}};
    graph.at("B").exits = {{"west", "T"}};
    expectPath(search, graph, "S", "T", {"S", "A", "B", "T"});
    expectPath(search, graph, "S", "T", {"S", "L", "T"}, false);
    expectPath(search, graph, "S", "L", {});
    expectPath(search, graph, "S", "L", {"S", "L"}, false);

    // Lock status applies to entering a destination, not leaving the start.
    expectPath(search, graph, "L", "T", {"L", "T"});
    expectPath(search, graph, "L", "L", {"L"});
    graph.at("T").locked = true;
    expectPath(search, graph, "S", "T", {});
    expectPath(search, graph, "S", "T", {"S", "L", "T"}, false);
}

void testDeterminism(Search search) {
    Graph graph;
    // Insert rooms and exits in an order different from traversal priority.
    for (const auto& name : {"Z", "W", "S", "E", "N", "T", "U", "D"})
        addRoom(graph, name);
    graph.at("S").exits = {
        {"down", "D"}, {"up", "U"}, {"west", "W"}, {"south", "Z"},
        {"east", "E"}, {"north", "N"}
    };
    graph.at("N").exits["east"] = "T";
    graph.at("E").exits["north"] = "T";
    graph.at("Z").exits["east"] = "T";
    graph.at("W").exits["north"] = "T";
    graph.at("U").exits["east"] = "T";
    graph.at("D").exits["east"] = "T";

    const SearchResult first = search(graph, "S", "T", true);
    require(first.path == std::vector<std::string>({"S", "N", "T"}),
            "North must win an equal-length route tie");
    for (int repeat = 0; repeat < 20; ++repeat) {
        graph.rehash(static_cast<std::size_t>(11 + repeat * 13));
        graph.at("S").exits.rehash(static_cast<std::size_t>(11 + repeat * 7));
        const SearchResult next = search(graph, "S", "T", true);
        require(next.path == first.path &&
                next.verticesExplored == first.verticesExplored &&
                next.totalCost == first.totalCost,
                "Hash-table iteration affected the search result");
    }

    graph.at("S").exits.erase("north");
    expectPath(search, graph, "S", "T", {"S", "E", "T"});
    graph.at("S").exits.erase("east");
    expectPath(search, graph, "S", "T", {"S", "Z", "T"});
    graph.at("S").exits.erase("south");
    expectPath(search, graph, "S", "T", {"S", "W", "T"});
    graph.at("S").exits.erase("west");
    expectPath(search, graph, "S", "T", {"S", "U", "T"});
    graph.at("S").exits.erase("up");
    expectPath(search, graph, "S", "T", {"S", "D", "T"});
}

void testFloorConnections(Search search) {
    Graph graph;
    for (const auto& name : {"Lower", "Upper", "Side"}) addRoom(graph, name);
    graph.at("Lower").exits = {{"up", "Upper"}};
    graph.at("Upper").exits = {{"down", "Lower"}, {"east", "Side"}};
    graph.at("Side").exits = {{"west", "Upper"}};
    graph.at("Lower").terrainCost = 4;
    graph.at("Upper").terrainCost = 2;
    graph.at("Upper").floor = 2;
    graph.at("Upper").camp = true;
    graph.at("Side").terrainCost = 3;
    graph.at("Side").floor = 2;
    graph.at("Side").requiredKey = "silver key";
    graph.at("Side").enemyBehavior = "patrol";
    graph.at("Side").rested = true;
    expectPath(search, graph, "Lower", "Side", {"Lower", "Upper", "Side"});
    expectPath(search, graph, "Side", "Lower", {"Side", "Upper", "Lower"});
    graph.at("Upper").locked = true;
    expectPath(search, graph, "Lower", "Side", {});
    expectPath(search, graph, "Lower", "Side", {"Lower", "Upper", "Side"}, false);
}

void testInvalidCosts(Search search) {
    Graph graph;
    addRoom(graph, "S");
    addRoom(graph, "T");
    graph.at("S").exits["east"] = "T";
    for (const int invalid : {0, -1, std::numeric_limits<int>::min()}) {
        graph.at("T").terrainCost = invalid;
        const Graph before = graph;
        bool rejected = false;
        try {
            (void)search(graph, "S", "T", true);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        require(rejected, "Search accepted a nonpositive terrain cost");
        require(sameGraph(graph, before), "Rejected search mutated the graph");
        // Missing endpoints retain their established empty-result contract.
        expectPath(search, graph, "unknown", "T", {});
    }

    graph.at("T").terrainCost = std::numeric_limits<int>::max();
    expectPath(search, graph, "S", "T", {"S", "T"});
    addRoom(graph, "U");
    graph.at("T").exits["up"] = "U";
    bool overflowRejected = false;
    try {
        (void)search(graph, "S", "U", true);
    } catch (const std::overflow_error&) {
        overflowRejected = true;
    }
    require(overflowRejected, "Search allowed the result cost to wrap around");
}

void testWeightedAlternativeRoutes() {
    Graph graph;
    for (const auto& name : {"S", "H", "A", "B", "T"}) addRoom(graph, name);
    // Two expensive edges beat three cheap edges in hop count, but not cost.
    // Reverse edges make this a cyclic graph with genuine alternative routes.
    graph.at("S").exits = {{"north", "H"}, {"east", "A"}};
    graph.at("H").terrainCost = 4;
    graph.at("H").exits = {{"south", "S"}, {"east", "T"}};
    graph.at("A").exits = {{"west", "S"}, {"east", "B"}};
    graph.at("B").exits = {{"west", "A"}, {"north", "T"}};
    graph.at("T").exits = {{"west", "H"}, {"south", "B"}};
    expectPath(breadthFirstSearch, graph, "S", "T", {"S", "H", "T"});
    expectPath(dijkstraSearch, graph, "S", "T", {"S", "A", "B", "T"});
    require(breadthFirstSearch(graph, "S", "T").totalCost == 5,
            "BFS did not record the true cost of its two-edge route");
    require(dijkstraSearch(graph, "S", "T").totalCost == 3,
            "Dijkstra did not find the lower-cost three-edge route");

    graph.at("A").locked = true;
    expectPath(dijkstraSearch, graph, "S", "T", {"S", "H", "T"});
    expectPath(dijkstraSearch, graph, "S", "T", {"S", "A", "B", "T"}, false);

    // Returning to unit costs makes the algorithms agree on edge-optimal paths.
    graph.at("A").locked = false;
    graph.at("H").terrainCost = 1;
    expectPath(dijkstraSearch, graph, "S", "T", {"S", "H", "T"});
}

} // namespace

int main() {
    try {
        for (Search search : {breadthFirstSearch, dijkstraSearch}) {
            testEndpoints(search);
            testShortestRouteAndCycles(search);
            testLocks(search);
            testDeterminism(search);
            testFloorConnections(search);
            testInvalidCosts(search);
        }
        testWeightedAlternativeRoutes();
        std::cout << "Pathfinding tests passed (BFS and weighted Dijkstra).\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Pathfinding test failed: " << error.what() << '\n';
        return 1;
    }
}
