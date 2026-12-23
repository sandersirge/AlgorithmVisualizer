# Algorithm Visualizer

[![CI](https://github.com/sandersirge/AlgorithmVisualizer/actions/workflows/ci.yml/badge.svg)](https://github.com/sandersirge/AlgorithmVisualizer/actions/workflows/ci.yml)

A desktop app that shows sorting, pathfinding, graph algorithms and data structures step by step: play, pause, step
forward and back, scrub to any step and change the speed, with live counters and the pseudocode line
that produced each step.

Written in C++23 with [SFML 3.1](https://www.sfml-dev.org/) for drawing and
[Dear ImGui](https://github.com/ocornut/imgui) (through [ImGui-SFML](https://github.com/SFML/imgui-sfml))
for the panels.

**Web version:** the same app runs in the browser, feature for feature, in
[`web/`](web/README.md) (Angular and TypeScript; published to GitHub Pages by
[pages.yml](.github/workflows/pages.yml)).

![Bubble sort halfway](docs/screenshot.png)

| Sorting | Grid | Graph |
|---|---|---|
| ![Merge sort](docs/sorting.gif) | ![A* in a maze](docs/grid.gif) | ![Prim's spanning tree](docs/graph.gif) |

## Status

| Milestone | Contents | State |
|---|---|---|
| 1 | Core (events, coroutine step generators, player), Sorting tab | done |
| 2 | All 22 sorts, helper-array and counts strips | done |
| 3 | Grid tab: editor, mazes, BFS, DFS, bidirectional BFS, Dijkstra, greedy, A*, IDA*, JPS | done |
| 4 | Graph tab: Bellman-Ford, Floyd-Warshall, Johnson, Prim, Kruskal, Borůvka, topological sort, Tarjan SCC | done |
| 5 | CI, packages, release; collapsible panels, restyled side panels, Exit button | done |
| 1.1 | Undo/redo, saved settings, About dialog, high-DPI scaling, smoother painting; app icon, macOS app bundle, Linux AppImage; sanitizer, clang-tidy and GUI smoke-test CI | done ([DEVPLAN.md](DEVPLAN.md)) |

## Reading the animation

- **Caption:** a sentence at the top says what the current step does, with the real values:
  "Compare a[23] = 29 with a[24] = 24 → 29 > 24", "Copy aux[4] = 16 → a[8]",
  "Visit (6, 17)  g = 4.4  h = 24.4  f = 28.8".
- **Sorting:** numbers on the bars and indexes under them (when the bars are wide enough; the
  compared, swapped or written values are always labelled), pointers to the bars of the current step
  and the pivot, a bracket under the range being worked on, and swapped bars slide into place.
  Type your own numbers (0..999) to sort those instead of random data.
- **Grid:** lines from each reached cell to the cell it was reached from (the search tree), the path
  as a line, and a fading glow on the cells changed by the last steps.
- **Breakpoints:** click a pseudocode line (a red dot appears) and playing pauses each time that line
  runs, e.g. on every swap or every merge. Click it again to remove it.
- **Step slider:** ticks show where each pass, merge or node expansion starts, and triangles where a
  step hits a breakpoint. Point at it to see the step number, the unit and the pseudocode line; a click
  next to a breakpoint mark jumps to it.
- **Call stack:** recursive algorithms (merge, in-place merge, quick and 3-way quick sort, introsort,
  pdqsort, stooge, bitonic, MSD radix, IDA*, Tarjan) list their active calls, innermost on top: `mergeSort(0, 14)` inside
  `mergeSort(0, 29)`. Hover a row to see what that call works on (its range under the bars, or its
  cell or node). Merge sort's copies to and from `aux` fly between the two strips.
- **Whole steps:** `<<` and `>>` (or Shift+arrows) jump a whole pass, merge, partition or node
  expansion at a time; the tooltip says what one step is for the selected algorithm.
- **Python code:** switch *Pseudocode | Python* in the info panel to see a short, working Python
  implementation of the algorithm, with the lines of the current step highlighted. Clicking a code
  line sets a breakpoint on its pseudocode line. The snippets are in [`code/`](code/) and are tested
  by running them (`tests/code_snippets_test.py`). The data structures have one too: a short Python
  class each. While the Python view is on, the info panel scrolls the highlighted line into view.
- Everything can be switched off under **View**; the info panel keeps the pseudocode and counters.

## Sorting algorithms

| Family | Algorithms |
|---|---|
| Exchange | bubble, cocktail shaker, odd-even, gnome, comb |
| Selection | selection, cycle, pancake, heap |
| Insertion | insertion, binary insertion, Shell (Ciura gaps) |
| Merge and partition | merge, Timsort (simplified), in-place merge (SymMerge), quick (Lomuto), 3-way quick, dual-pivot quick, introsort, pdqsort (simplified), bitonic |
| Distribution | counting, radix LSD (base 10, 2, 16 and 256), radix MSD, bucket, bead (gravity) |
| Slow on purpose | stooge, bogo, sleep (simulated) |

Each comes with its pseudocode, best/average/worst time, space, stability and a short description.
**Sound** (View > Sound, off by default): a short tone per comparison and write, pitched by value,
with a sweep over the sorted values at the end.

**Race:** switch the sorting tab to *Race* and pick 2 to 4 algorithms. They sort the same input
in lanes above each other on one clock that counts operations: every tick each racer does one
comparison, swap or write. Whoever needs the fewest operations finishes first; the standings table
shows each racer's comparisons, moves and total. Change the input order to see the winner change
(insertion sort wins on nearly sorted data). Step, scrub and replay the race like a normal run.

**Benchmark chart:** switch the sorting tab to *Benchmark* to run several sorts on inputs of
n = 8 .. 2048 (up to 4096) and plot their comparisons, moves or steps on log-log axes next to n,
n log n and n². Straight lines show the growth rate; the table in the info panel divides by n log n
and n² so the constant factor shows. Pick sorted or reversed input to see best and worst cases (quick
sort on sorted input climbs with n²). Measuring runs a slice per frame, so the curves grow live.
Sorts that need extra memory show it under the bars: the helper array (`aux`) and the `counts`
array of counting, radix and bucket sort.

## Grid pathfinding

![Bidirectional BFS on random walls](docs/grid.png)

Draw walls and weighted cells (1-9) with the mouse (Ctrl+Z undoes), drag the start and goal, toggle diagonal moves
(never cutting corners) and generate mazes: recursive backtracker, randomized Prim, randomized
Kruskal, recursive division, Wilson's, Aldous-Broder, growing tree, sidewinder, binary tree, Eller's
(row by row), random walls, random weights. Moves cost 1 (1.4 diagonally) times the
weight of the cell entered. Tick *Watch it being built* to see a maze generator at work: Generate
then plays the generation in the normal player (speed, step back, captions, pseudocode, the
generator's sets in colour), and the search runs on the finished maze when it ends.

The informed searches take a **heuristic** (default, Manhattan, Euclidean, Chebyshev, octile, zero),
and weighted A\* a **weight** slider (w = 1 to 5).

**Race:** switch the grid tab to *Race* and pick 2 to 4 searches. They search the same grid side by
side on one clock that counts cell operations (reaching, visiting or scanning a cell; marking the
path is free), so the search that touches the fewest cells finishes first. The standings show each
path's steps and cost, with the cheapest in green: jump point search and A* finish long before BFS
and Dijkstra with the same path, while greedy best-first is quick but may take a detour.

| Family | Algorithms | Finds |
|---|---|---|
| Uninformed | breadth-first, depth-first, bidirectional BFS | fewest steps (DFS: any path) |
| Uninformed | Dijkstra, bidirectional Dijkstra | cheapest path |
| Informed | greedy best-first, A*, weighted A* (w = 1 to 5), IDA*, bidirectional A* (average potential), beam search (width 4) | greedy, beam: any path (beam may miss one); weighted A*: at most w times the cheapest; A*, IDA*, bidirectional A*: cheapest |
| Grid only | jump point search; Theta\* (any-angle: straight segments with line of sight) | JPS: cheapest when all weights are 1; Theta\*: never dearer than A\* |
| Maze solvers (grid only) | dead-end filling, left- and right-hand wall follower (an agent walks; notices going in circles) | dead-end filling: fewest steps; wall follower: any path in a perfect maze |
| Graph algorithms on the grid | Prim, Kruskal, Borůvka (spanning tree or forest of the open cells), connected components | edges drawn between cell centres |
| Incremental | LPA\*, D\* Lite | cheapest; paint walls or weights *while they run* and the path repairs itself, reusing earlier work. D\* Lite walks an agent along the path and replans from where it stands when its way is blocked |

## Graph algorithms

![Floyd-Warshall on a graph with negative weights](docs/graph.png)

The **toolbar** above the drawing has the edit tools (select, add node, add edge, delete, start,
goal), undo and redo, layout, fit and zoom; the grid tab has one with walls, eraser, weights, start
and goal. In a narrow window the less important buttons move into a *More* menu. *Add edge* works by
dragging from node to node or by clicking one and then the other, so it also works by touch; on the
web two fingers zoom and move the view. The *Select* tool does everything with the mouse: click adds
a node, dragging moves one, right-drag adds an edge, and a click on a node or edge opens its options.

A **right-click** on a node, an edge, empty space or a grid cell opens a menu of what you can do there:
set the start or goal, add or delete, change a weight, undo. Shift+F10 or the Menu key opens it from
the keyboard, and a long press on a touch screen (web). Right-drag still adds an edge or erases cells.

Build your own graph or start from a preset: random nearest-neighbour graph,
mesh, DAG, negative weights (no negative cycle), a negative cycle, two components, a flow network,
a bipartite graph, a graph with an Euler circuit, a large random graph (60+ nodes) and a grid mesh.
Up to 200 nodes (A-Z, then AA, AB, ...); edges can be directed and have negative weights. Zoom with
the mouse wheel, move the view with the middle button, **Fit view** (F) frames the graph and
**Layout** (L) arranges it with a force-directed layout. The **Edge list** section imports a pasted
list or a file picked in a dialog (`A B 4` or `1 2 4` per line, weight optional, `#` comments, `directed`, `start A`,
`goal B`) and copies or saves the current graph in the same format.

| Family | Algorithms |
|---|---|
| Shortest path (start to goal) | every search from the grid except JPS, plus **Bellman-Ford** (negative weights, detects negative cycles) |
| All pairs | **Floyd-Warshall**, **Johnson** (with a live distance matrix) |
| Minimum spanning tree | **Prim**, **Kruskal**, **Borůvka** (component colours, candidate/tree/dropped edges) |
| Directed graphs | **topological sort** (Kahn, in-degrees on the nodes), **Tarjan SCC** (index/low-link, component colours), **Kosaraju SCC** (two passes, the second on the reversed edges) |
| Connectivity | **articulation points and bridges** (Tarjan low-link) |
| Flow and matching | **Edmonds-Karp**, **Dinic** (max flow: flow/capacity on the edges, residual back arrows, the minimum cut at the end), **Hopcroft-Karp** (maximum bipartite matching) |
| Colouring | **greedy**, **DSatur**, **bipartiteness check** (shows an odd cycle) |
| Walks and tours | **Euler path/circuit** (Hierholzer: degree check, walk and splice), **TSP** nearest neighbour and **2-opt** (on shortest-path distances, so missing edges are detours) |

**Path query:** in Floyd-Warshall and Johnson, click a distance matrix entry to see its path drawn
on the graph, with the route and its cost. The algorithms keep a next-hop matrix next to the
distances (the first step of each best known path), so this also works while they run: Floyd-Warshall
shows the best route known so far, and says when a route is still being updated within a round.

On graphs A* uses the straight-line distance times the smallest weight per length of any edge, so
its estimate never overestimates.

## Data structures

The fourth tab runs operations on classic data structures step by step:

| Structure | Shows |
|---|---|
| Binary min-heap | insert (sift up), extract-min (sift down), linear-time build-heap; tree and array side by side |
| Binary search tree | insert, find, delete with its three cases |
| AVL tree | heights and balance factors under every node, LL/RR/LR/RL rotations |
| Red-black tree | recolouring and rotations on insert and delete |
| Hash table | separate chaining, and linear probing with tombstones; load factor, growing and rehashing |
| Union-find | union by rank and path compression, a forest above its parent and rank arrays |

The operations are random (size and seed, R for a new list) or typed, e.g.
`insert 50 30 70, delete 30, find 70`, `build 9 4 7 1, extract` or `union 1 2, find 2`. Click an
operation in the list to jump to it; Shift+arrows step a whole operation. Nodes glide to their new
places during rotations, rehashing and path compression. Captions, pseudocode, counters, the quiz,
the step log and export work as in the other tabs.

## Quiz mode and export

**Quiz:** tick *Ask me what happens next* in the info panel. Playback then stops before each
compare, swap, cell expansion or edge decision and asks what comes next, with three wrong answers
taken from nearby steps of the same run. Click an answer or press 1-4; a wrong one turns red, and
*Show me* gives the answer away. The score counts first tries.

**Export:** the *Export* section at the bottom of the info panel saves the run's step log (every step
with its pseudocode line and caption, as text) or records the drawing area as an animated GIF while
you play, step or edit; click *Stop* to save it. Files go to `Pictures/Algorithm Visualizer` in your
home folder. The GIF encoder is the app's own (`core/gif_writer`): each frame gets its own palette and
only the part that changed is stored.

**Scenarios:** the *Scenario* section (below Export) saves the tab's input, algorithm and step as a
JSON file (`algoviz-<tab>-<date>.json` in the same folder) or copies it as a short code that fits in
a link. *Browse…* (web: *Open file…*) picks a file, *Load* takes a file path, a code or a web app link, and *Paste JSON* takes the text itself;
files and codes work in both the desktop app and the web version. Loading a grid or graph is one undo
step. Broken input gives a clear message; an unknown algorithm keeps the current one, with a note.
In grid rows, `#` is a wall, `.` an open cell and `2`-`9` a weight. From the command line:
`algoviz --scenario FILE|CODE|LINK` opens the scenario's tab at its step.

## Interface

Both apps share one design system: spacing, corner radii, font sizes and motion timings are defined
once per app (`theme::tokens` in `inc/gui/theme.hpp`, CSS custom properties at the top of
`web/src/styles.scss`) with the same values, which tests in both check. The dark theme is deep indigo
and slate and the light theme warm neutral, with raised cards, a teal second accent for the section
titles and a soft vignette around the drawing; all text reaches WCAG AA contrast and control edges
3:1. Buttons, tabs and collapsible
sections fade on hover and when they open, and switching tabs fades the canvas in. *Reduce motion*
turns all of it off.

## Accessibility

*About → View* (desktop) or the *View* menu (web) has:
- **Theme:** dark (the default) or light; the web version follows the system's setting on a first
  visit.
- **Palette:** standard or colour-blind safe (Okabe-Ito colours; the marks stay apart under
  protanopia, deuteranopia and tritanopia, which a test checks).
- **Patterns as well as colours:** hatching and dots inside marked bars, cells and nodes, dashed and
  dotted edges for candidate and rejected edges; the legend shows the same.
- **Text size:** 100, 125 or 150 %.

All text meets WCAG AA contrast in every theme. In the web version the playback buttons are labelled
for screen readers, the canvas has a text description, and the step caption is announced (at most
every 1.5 s). On the desktop, Tab starts keyboard navigation of the panels; until then the keys stay
the tab's shortcuts.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
build/bin/algoviz
```

Or `make`, `make run`, `make test`. Details for every platform, CLion, the CI and releases:
[docs/building.md](docs/building.md). Ready-made downloads are attached to the
[releases](https://github.com/sandersirge/AlgorithmVisualizer/releases): `algoviz.exe` for Windows, an
AppImage and a plain program for Linux, and `Algorithm Visualizer.app` for macOS (not notarized: open it
the first time with right-click > Open). `SHA256SUMS.txt` lists their checksums. SFML 3.1 is used when installed (MSYS2:
`pacman -S mingw-w64-ucrt-x86_64-sfml`, Homebrew: `brew install sfml`) and downloaded and built
otherwise. Configure with `-DALGOVIZ_BUILD_GUI=OFF` to build only the algorithms and tests.

## Web version

[`web/`](web/README.md) is an Angular 22 app with the same features as the desktop app: all four
tabs and every algorithm, ported to TypeScript (generator functions in place of the C++ coroutines;
the same seeds give the same inputs, mazes and graphs), the sorting race and benchmark, the grid race,
quiz, breakpoints, saved settings and GIF recording. A parity test (`tests/parity_test.cpp` and
`web/src/app/core/parity.spec.ts`) hashes the events of every algorithm on fixed inputs on both sides
against one fixture, so the two versions cannot drift apart unnoticed. It works on phones from 320 px wide. In place of command line
options the web version takes them in the address, for example
`#/sorting?view=race&size=40&seed=7&step=120` or `#/graph?algorithm=floyd_warshall&query=A,J`
(any settings key works, and `no-settings` starts from the defaults); **Copy link** under Export
makes one for what is on screen. Export there is also a PNG or a video of the drawing (WebM/MP4).

```sh
cd web
npm ci
npm start              # http://localhost:4200
npx ng test --watch=false
```

## Keys

| Key | Action |
|---|---|
| Space | play / pause |
| Left / Right | step back / forward |
| Shift+Left / Shift+Right | a whole step back / forward: a pass, merge, partition, node expansion, ... |
| Home / End | restart / jump to the end |
| + / - | faster / slower |
| Ctrl+K (Cmd+K) | search algorithms and actions |
| Z | focus mode on / off |
| ? | the list of shortcuts of the current tab |
| R | new random input / maze / graph / operations; in the benchmark: measure again |
| V A E X S G (graph) | tools: select, add node, add edge, delete, set start, set goal |
| L / F (graph) | arrange the nodes / fit the view |
| Delete (graph) | delete the node or edge that is selected or under the mouse |
| W E H S G (grid) | tools: wall, erase, weight, start, goal |
| 1-9 / D (grid) | paint this weight / diagonal moves on or off |
| Esc (graph, grid) | cancel the edge, back to the default tool |
| Ctrl+[ / Ctrl+] (or [ and ]) | hide / show the left and right panel |
| Ctrl+Z / Ctrl+Y | undo / redo an edit of the grid or graph (also Ctrl+Shift+Z) |
| F1 | about: version, links and licences |
| Ctrl+ / Ctrl- / Ctrl+0 | larger / smaller / automatic interface size |
| Ctrl+Q | exit (or the Exit button at the bottom of the left panel) |

**First-run tour:** on the first start five short tips point at the main controls. Enter or Right goes
on, Left goes back, Esc ends it. Start it again from About > *Show the tour* (web: the View menu) or
by searching for "tour".

**Search** (Ctrl+K, or the magnifier) finds any algorithm, data structure, maze, graph preset or action
by name, abbreviation or topic, such as `a*`, `dstar`, `quick 3`, `mst` or `max flow`. Open it with a
text with `--option search=TEXT` (web: `?search=TEXT`).

**Focus mode** (Z, or the button beside `?`): the drawing, its caption and the playback bar fill the
window. Z, Esc or the corner button brings everything back as it was; `[` or `]` leaves it with that
panel open. Start in it with `--option focus=on` (web: `?focus=on`).

The side panels can be resized by dragging their inner edge (double-click it for the default width;
drag it far enough in to collapse the panel) and collapsed with the double-arrow button in their
header; opening and closing animate, unless *Reduce motion* is ticked in About → View (web: the View
menu, or the system setting). Every category in the panels is a card that folds with its header
(click, Enter or Space); the button next to the panel's double arrow folds or unfolds all of them.
Fold states are remembered as `section.<tab>.<id>` and can be set with
`--option section.grid.maze=closed` (web: `?section.grid.maze=closed`).

The status bar along the bottom shows what runs (ready, playing, paused, finished, editing, recording a GIF,
quiz, race, benchmark), the step and percentage, the speed (click it to change the speed), the input,
the theme (click it to switch) and the last message, which fades after a few seconds. It drops its
least important items in a narrow window; turn it off under View (`--option status_bar=off`).

The app remembers its settings between runs (window size, open panels and their widths, the last tab, algorithms,
speeds, input sizes and view options) in `%APPDATA%\AlgorithmVisualizer\settings.ini` on Windows,
`~/Library/Application Support/AlgorithmVisualizer/` on macOS and `~/.config/algorithm-visualizer/`
on Linux. Start with `algoviz --no-settings` to ignore them; `algoviz --help` lists all options.

The file dialog on Linux needs `zenity` or `kdialog`; without them, type the path.

On high-DPI screens the interface scales with the screen (Windows: the monitor's DPI; Linux:
`GDK_SCALE`/`QT_SCALE_FACTOR`; macOS scales the window itself). The size can also be set by hand in
the About dialog (F1) or with Ctrl+ and Ctrl-.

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
state; every event stores what it overwrote, so stepping back undoes it. Copies of the state at
regular steps (keyframes) make jumping anywhere on the step slider quick even on long runs. The tests check every
algorithm's result (and stability), that replaying its events gives the same result and that
undoing all of them restores the input. Path searches are compared with a reference Dijkstra/BFS
on random grids, and the mazes are checked to be perfect (connected, no loops).

Path searches are written against a small `SearchSpace` interface (nodes, moves with costs, a
heuristic), so the grid and the graph view share them. The graph tests compare every graph
algorithm with simple reference implementations (Bellman-Ford, Kruskal, Kosaraju) on random graphs,
including negative weights and negative cycles. A fuzz test sends random inputs of random sizes
through every algorithm (more rounds every night, under the sanitizers), and `gui_logic_test`
checks that every step of every algorithm gets a caption.

[docs/adding-an-algorithm.md](docs/adding-an-algorithm.md) shows how to add an algorithm: tracer,
generator, registry entry and tests.

`algoviz --screenshot out.png --mode 2 --preset 3 --algorithm floyd_warshall --step 60` saves a
picture of a tab (0 sorting, 1 grid, 2 graph) with an input preset at a given step; the algorithm ids are in `src/core/sorts/*.cpp`,
`src/core/paths/*.cpp` and `src/core/graph_algorithms/*.cpp`. The screenshots above were made this way, and the GIFs with
[docs/make_gifs.py](docs/make_gifs.py). The same options work with `--record out.gif` (an animated GIF
from `--step` to `--to`, with `--frames`, `--delay` and `--motion K` to draw each step's animation in
K frames) and `--step-log out.txt` (every step in words),
and `--option quiz=on` shows a quiz question. `--scenario S` opens a saved scenario (with
`--step N` overriding its step), and `--option theme=light`, `palette=colour-blind`, `patterns=on`
and `text_size=150` pick the View settings.
