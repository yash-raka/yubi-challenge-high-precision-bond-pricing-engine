CXX ?= g++
CXXFLAGS := -std=c++20 -O3 -Wall -Wextra -Werror -pedantic -pthread -Isrc
BUILD_DIR := build

.PHONY: all build test run clean

all: build

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

build: $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) src/main.cpp -o $(BUILD_DIR)/bond_pricer
	$(CXX) $(CXXFLAGS) tests/test_suite.cpp -o $(BUILD_DIR)/test_suite

test: build
	./$(BUILD_DIR)/test_suite

run: test
	./$(BUILD_DIR)/bond_pricer --data-dir data --settlement 2026-06-15 --bench-count 20000

clean:
	rm -rf $(BUILD_DIR)
