#pragma once

#include "DungeonGenerator.h"
#include "LinkedList.h"
#include <cstdint>
#include <stack>
#include <string>
#include <unordered_map>

class Game {
    LinkedList<std::string> inventory;
    std::unordered_map<std::string, Room> rooms;
    std::stack<std::string> moveHistory;
    std::string currentRoom;
    std::string exitRoom = "Treasury";
    int playerHP = 100;
    int playerAttack = 10;
    int armor = 0;
    bool hasWeapon = false;
    bool gameOver = false;
    bool won = false;
    bool procedural;
    std::uint32_t dungeonSeed;
    std::string searchAlgorithm;
    std::string generationAlgorithm;
    std::uint64_t turn = 0;

    void buildWorld();
    void processCommand(const std::string& command);
    void cmdLook();
    void cmdGo(const std::string& direction);
    void cmdTake(const std::string& item);
    void cmdInventory();
    void cmdUse(const std::string& item);
    void cmdAttack();
    void cmdUndo();
    void cmdStats();
    void cmdHelp();
    void cmdWait();
    void cmdMap() const;
    void cmdRest();
    void cmdCompare() const;
    void cmdPathfinding(const std::string& algorithm);
    void advanceEnemies();
    bool unlock(Room& destination);
    std::string toLower(const std::string& text) const;
    void printBanner() const;
    void printSep() const;

public:
    Game(std::uint32_t seed, int width = 5, int height = 5, bool classic = false,
         const GenerationOptions& options = {}, const std::string& pathfinding = "bfs");
    void run();
};
