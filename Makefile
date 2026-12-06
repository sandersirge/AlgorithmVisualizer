# Shortcuts around CMake (the real build). Needs CMake 3.28+, a C++23 compiler and, for the app,
# SFML 3.1 (downloaded automatically when it is not installed). Dear ImGui is always downloaded.
#   make            configure (first time) and build into build/
#   make run        build and start the app
#   make test       build and run the tests
#   make format     clang-format every source file (use the CI's version: pip install clang-format==21.1.8)
#   make format-check  report formatting differences without changing files
#   make sanitize   build and run the tests with AddressSanitizer + UBSan (GCC or Clang) in build-sanitize/
#   make tidy       clang-tidy on the core and the tests (needs a build folder with compile_commands.json)
#   make clean      remove build/
# Options: make BUILD_TYPE=Debug, make BUILD_DIR=build-wsl

BUILD_DIR ?= build
BUILD_TYPE ?= Release
CMAKE ?= cmake
CLANG_FORMAT ?= clang-format
CLANG_TIDY ?= clang-tidy
SOURCES = $(wildcard src/*.cpp src/*/*.cpp src/*/*.hpp src/*/*/*.cpp src/*/*/*.hpp inc/*/*.hpp tests/*.cpp tests/*.hpp)

all: $(BUILD_DIR)/CMakeCache.txt
	$(CMAKE) --build $(BUILD_DIR) --parallel

$(BUILD_DIR)/CMakeCache.txt:
	$(CMAKE) -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=$(BUILD_TYPE)

run: all
	$(BUILD_DIR)/bin/algoviz

test: all
	ctest --test-dir $(BUILD_DIR) --output-on-failure

format:
	$(CLANG_FORMAT) -i $(SOURCES)

format-check:
	$(CLANG_FORMAT) --dry-run --Werror $(SOURCES)

sanitize:
	$(CMAKE) -S . -B build-sanitize -DCMAKE_BUILD_TYPE=Debug -DALGOVIZ_BUILD_GUI=OFF -DALGOVIZ_SANITIZE=ON
	$(CMAKE) --build build-sanitize --parallel
	ctest --test-dir build-sanitize --output-on-failure

tidy: $(BUILD_DIR)/CMakeCache.txt
	$(CLANG_TIDY) -p $(BUILD_DIR) --quiet $(wildcard src/core/*.cpp src/core/*/*.cpp tests/*.cpp)

clean:
	$(CMAKE) -E rm -rf $(BUILD_DIR)

.PHONY: all run test format format-check sanitize tidy clean
