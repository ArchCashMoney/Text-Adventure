CXX = c++
CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -Wpedantic
PYTHON = python3
BUILD = build
HEADERS = Game.h Room.h LinkedList.h DungeonGenerator.h Pathfinding.h
ALGORITHMS = DungeonGenerator.cpp Pathfinding.cpp

.PHONY: all test benchmark clean
all: $(BUILD)/dungeon

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/dungeon: main.cpp Game.cpp $(ALGORITHMS) $(HEADERS) | $(BUILD)
	$(CXX) $(CXXFLAGS) main.cpp Game.cpp $(ALGORITHMS) -o $@

$(BUILD)/dungeon_tests: tests/dungeon_tests.cpp $(ALGORITHMS) $(HEADERS) | $(BUILD)
	$(CXX) $(CXXFLAGS) -I. tests/dungeon_tests.cpp $(ALGORITHMS) -o $@

$(BUILD)/pathfinding_tests: tests/pathfinding_tests.cpp Pathfinding.cpp Pathfinding.h Room.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -I. tests/pathfinding_tests.cpp Pathfinding.cpp -o $@

$(BUILD)/benchmark: benchmark.cpp $(ALGORITHMS) $(HEADERS) | $(BUILD)
	$(CXX) $(CXXFLAGS) benchmark.cpp $(ALGORITHMS) -o $@

test: $(BUILD)/dungeon $(BUILD)/dungeon_tests $(BUILD)/pathfinding_tests
	./$(BUILD)/pathfinding_tests
	./$(BUILD)/dungeon_tests
	$(PYTHON) tests/game_smoke.py ./$(BUILD)/dungeon
	$(PYTHON) tests/expanded_game_smoke.py ./$(BUILD)/dungeon

benchmark: $(BUILD)/benchmark
	./$(BUILD)/benchmark

clean:
	rm -rf $(BUILD)
