# Algorithm Visualizer

A desktop app that shows sorting and pathfinding/graph algorithms step by step: play, pause, step
forward and back, scrub to any step and change the speed, with live counters and the pseudocode line
that produced each step.

Written in C++23 with [SFML 3.1](https://www.sfml-dev.org/) for drawing and
[Dear ImGui](https://github.com/ocornut/imgui) (through [ImGui-SFML](https://github.com/SFML/imgui-sfml))
for the panels.

![Bubble sort halfway](docs/screenshot.png)

## Status

| Milestone | Contents | State |
|---|---|---|
| 1 | Core (events, coroutine step generators, player), Sorting tab, 4 sorts | done |
| 2 | All 22 sorts | planned |
| 3 | Grid tab: editor, mazes, BFS, DFS, greedy, A*, IDA*, Dijkstra, bidirectional BFS, JPS | planned |
| 4 | Graph tab: Bellman-Ford, Floyd-Warshall, Johnson, Prim, Kruskal, Borůvka, topological sort, Tarjan SCC | planned |
| 5 | CI, packages, release | planned |

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
build/bin/algoviz
```

Or `make`, `make run`, `make test`. SFML 3.1 is used when installed (MSYS2:
`pacman -S mingw-w64-ucrt-x86_64-sfml`, Homebrew: `brew install sfml`) and downloaded and built
otherwise. Configure with `-DALGOVIZ_BUILD_GUI=OFF` to build only the algorithms and tests.

## Keys

| Key | Action |
|---|---|
| Space | play / pause |
| Left / Right | step back / forward |
| Home / End | restart / jump to the end |
| + / - | faster / slower |
| R | new random input |

## How it works

Every algorithm is a C++20 coroutine that `co_yield`s one `Event` per step (compare, swap, write,
mark sorted, ...). A tracer performs the operation on the algorithm's own copy of the data and returns
the event, so the algorithms read like their textbook versions:

```cpp
co_yield t.compare(j, j + 1, LINE);
if (t.greater()) {
    co_yield t.swap(j, j + 1, LINE);
}
```

The `Player` pulls events only when they are needed, records them, and applies them to the visual
state; every event stores what it overwrote, so stepping back undoes it. The tests check every
algorithm's result (and stability), that replaying its events gives the same result and that
undoing all of them restores the input.

`algoviz --screenshot out.png --step 1200` saves a picture of the app at a given step (used for the
screenshot above).
