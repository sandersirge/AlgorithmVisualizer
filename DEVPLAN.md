# Development plan

What could make Algorithm Visualizer better after v1.0.0, grouped into release-sized phases. Each
item says what to do, why, roughly how big it is (**S** = an evening, **M** = a few days,
**L** = a week or more) and where in the code it starts.

## Progress

Items marked **done** below are released: phase 1 in v1.1.0, 2.1, 2.2, 2.4 and 2.5 in v1.2.0, and
2.3, 2.6, 2.7, 2.9, 2.10, all of phase 3 and the web version (4.4) in v1.3.0, and 2.8, 4.1, 4.2, 4.3, 4.6 and the interface
passes below in v1.4.0. Notes:

- 1.2: `cppcoreguidelines-avoid-reference-coroutine-parameters` is *not* enabled. Every algorithm
  takes its long-lived tracer (and graph or problem) by reference, so the check would flag ~60
  intentional parameters. Instead `Generator` carries `[[clang::coro_lifetimebound]]` and Clang
  builds treat `-Wdangling` as an error: that rejects exactly the dangerous case (a temporary bound to
  a reference parameter), including the `YIELD_FROM` pattern behind 896b322.
- 1.4: one interface scale for fonts, ImGui styles, panels and drawing sizes (`scale::px` in
  `inc/gui/scale.hpp`). Detected from the monitor's DPI on Windows (also when the window moves to
  another monitor) and from `GDK_SCALE`/`GDK_DPI_SCALE`/`QT_SCALE_FACTOR` on Linux (X11 has no
  per-monitor scale; `Xft.dpi` is not read). macOS keeps 1: the bundle is not marked high-resolution
  capable, so macOS scales the window. The user can override it (About dialog, Ctrl+ / Ctrl-).
- 1.10: the macOS app is ad-hoc signed, not notarized (that needs an Apple developer account), so the
  first start still needs right-click > Open.
- 1.11 stays open: ImGui-SFML has no release for ImGui 1.92 yet.
- 2.1 / 2.2 (v1.2.0): breakpoints are per pseudocode line and pause *after* the event on that
  line. Coarse steps use `Event::begins`, set by the algorithms through `beginStep()`; each
  registry entry names its unit (`stepUnit`), and a test checks that every algorithm with a unit marks
  several step starts. Gnome and stooge sort have none (gnome sort has no passes; stooge sort's
  recursion has no natural level to stop at).
- 2.5: drawn with ImGui's draw list (no ImPlot). `SortBenchmark` (core) measures incrementally and is
  tested against replays; a run over 4M steps ends that algorithm's curve (stooge, bogo, quadratic
  sorts at large n).
- 2.7: the player has a gate (`Player::setGate`): a predicate on the next event that holds playback
  before it until `openGate()`. The tabs describe events in a few words (`describe`), and the wrong
  answers are other descriptions from up to 400 steps around, the same kind of event first.
- 2.10: GIF only, no MP4 (that would need FFmpeg or a video library). The encoder is our own
  (`core/gif_writer`, LZW, a median-cut palette per frame, changed rectangle only), tested by decoding
  its files back in `gif_test`. `--record` and `--step-log` go through the screenshot path.
- 3.1 / 3.2 / 3.4 so far: introsort, dual-pivot quick sort, binary insertion sort, radix LSD in base
  2 and 16; weighted A\* (fixed w = 2, no slider yet) and bidirectional Dijkstra (reverse costs from
  `Grid::predecessors`); Wilson's, Aldous-Broder, growing tree, sidewinder and binary tree mazes.
- 4.4: not WebAssembly but a port: the core (events, player, tracers, 27 sorts (32 by now), 11 path searches, 11
  mazes, 7 graph algorithms, presets) is TypeScript in `web/src/app/core`, with generators in place
  of the coroutines and SplitMix64 on BigInt so seeds give the same data as the desktop app (graph
  presets were compared against `graph.cpp` output). The UI is Angular with canvas drawing and its
  own animations. The web tests (vitest) mirror the core tests at smaller sizes; CI builds and tests
  `web/`, and `pages.yml` publishes it.
- Parity of the two versions (after 4.4): the web version got the sorting race and benchmark, the
  grid race (the `Race`/`SortBenchmark` cores ported with their tests), saved settings with the
  desktop keys in localStorage, address options in place of the command line (`?algorithm=`,
  `view`, `step`, `preset`, any settings key, `no-settings`, plus a Copy link button) and GIF
  recording (the `GifWriter` ported). The desktop app got the web version's step animations
  (`StepClock` in the core, `gui/motion.hpp`; a "Smooth motion" option in each tab's View section
  and `--option progress=F` for screenshots mid-step). `parity_test` (C++) and `parity.spec.ts` (web)
  hash the events of all 530 runs (every algorithm on fixed arrays, mazes and presets) against one
  fixture, `web/src/app/core/parity-fixture.ts`; regenerate it with `parity_test <fixture> --write`
  after a deliberate change made on both sides. Writing it found a hang: bidirectional Dijkstra on
  a graph with a negative edge could re-parent a finished node into a cycle and loop forever while
  reading the path back (fixed in both versions: finished nodes keep their parent).
- From now on a feature lands in both versions (`src/` and `web/`) in the same change.
- 2.6: a sine tone per compare/swap/write in the sorting tab's animation view, pitch 120-1200 Hz on
  a log scale over the input's values, at most 45 tones/s (newest wins, shorter tones when fast),
  silent while seeking, an ascending sweep at the end. SFML Audio on the desktop (`gui/sound`, with
  miniaudio it stays silent when there is no audio device), Web Audio on the web; settings
  `sort.sound` and `sort.volume`. The race and benchmark views stay silent.
- 3.3: LPA\* and D\* Lite (family "Incremental"). An edit during a run of one of them does not
  restart it: the difference becomes a cost change at the current step (`SearchProblem::changes`),
  the run applies it at its next check and repairs, and the tab replays the run with its change list
  and seeks back. Runs are deterministic, so seeking and undo work across edits; editing in the past
  drops later changes. D\* Lite walks an agent along the path and replans where it stands.
- 3.5: all of it. Flow uses a new event, `EdgeLabel` (the flow on an edge), and `EdgeMark::Cut`;
  capacities are the edge weights, source/sink the start/goal, and the minimum cut is shown at the
  end. TSP uses shortest-path distances, so the graph need not be complete. New presets: flow
  network, bipartite, Euler. Tested against brute-force or simpler references (`flow_test`,
  `graph_more_test` and their web twins). The parity fixture now holds 811 runs (1109 after the rest of phase 3).
- 3.1: pdqsort recurses on both sides and uses 16 as its insertion threshold (real: 24); a
  hill-climbed killer input in the tests reaches the heap sort fallback. The "block merge sort" is
  SymMerge (Go's `sort.Stable`: O(n log² n) swaps, no buffer), not WikiSort/GrailSort. Bead sort
  writes back the row widths, not the values (`rebuildsValues`: tests give it plain keys). Sleep
  sort is simulated tick by tick; same-tick values wake in index order.
- 3.2: heuristics and the weight live on `SearchProblem`; "default" is the old behaviour, so the old
  runs kept their hashes. Bidirectional A\* uses the average potential (bidirectional Dijkstra on
  adjusted, never negative costs), so the usual stopping rule is exact. Theta\*'s segments cost
  min(ceil(10 × length), octile) × the heaviest cell crossed. Beam search (width 4) and the wall
  followers are not complete, so they are grid-tab extras (`gridAlgorithms()`) that do not race.
- 3.4: every maze generator is a coroutine (`core/mazes`) yielding the new `CellWeight` event plus
  marks and sets; `generateMaze` runs it to the end and gives the same grids as before (tested
  against the old output's hashes).
- 3.6: `GridGraph` (open cells as nodes, an edge per move, weight = mean of both directions) with
  grid versions of Prim, Kruskal, Borůvka and connected components; the graph tab's own algorithms
  stop at 200 nodes (4.3).
- 2.8: Python only. Each snippet is `code/<id>.py` with `# @k` markers on the lines that carry out
  pseudocode line k (`# also: ids` lets one file serve several entries). CMake compiles them into
  the app (`cmake/code_snippets.cmake`); `npm run code` writes the committed
  `web/src/app/core/code-snippets.ts`, and `code_test` fails when the two differ.
  `tests/code_snippets_test.py` runs every snippet against references (skipped without Python).
  The data structures have no snippets yet.
- 4.1: seven structures (binary heap, BST, AVL, red-black with insert and delete, hash tables with
  chaining and with linear probing, union-find), each a registry entry whose coroutine runs a random
  or typed operation list; new `Struct*` events with `StructureState` apply/undo in both versions.
- 4.3: at most 200 nodes (the all-pairs events keep the next hop + 1 in a byte, so 254 is the hard
  limit); names go on as AA, AB, ...; the distance matrix shows the first 30 rows and columns. The
  layout is Fruchterman-Reingold from the current positions, rounded every round so both versions
  give the same positions.
- 2.8 for the data structures: `code/<structure id>.py`, one Python class per structure; the tests
  run them against references (heap order, BST order, AVL heights, red-black rules, hash contents and
  load limits, union-find partitions). The info panel scrolls the highlighted Python line into view
  when it changes.
- 4.2: a scenario is one tab's input as JSON (`"format": "algoviz-scenario"`, version 1: tab,
  algorithm, input, step) or a share code (a compact binary encoding with a checksum, base64url;
  walls as runs or a bitmap, whichever is smaller). Our own JSON reader/writer in `core/json`
  (numbers written as JavaScript writes them, so both versions give the same text) and
  `core/scenario`, mirrored in `web/src/app/core/scenario.ts`; both test files expect the same codes,
  texts and error messages. Desktop `--scenario FILE|CODE|LINK`; web links carry `scenario=`.
- 4.6: one colour table per theme and palette (dark/light × standard/colour-blind, Okabe-Ito marks)
  in `gui/theme` and `web/src/app/shared/theme.ts`; settings `app.theme`, `app.palette`,
  `app.patterns`, `app.text_size`. Tests check WCAG AA contrast for every text colour and that the
  colour-blind marks stay apart (CIEDE2000 ≥ 10) under simulated protanopia, deuteranopia and
  tritanopia (Machado 2009). Patterns: hatching and dots in bars, cells and nodes, dashed and dotted
  edges. Web: ARIA labels, focus outlines, a text alternative for the canvas and a polite live
  caption; desktop: ImGui keyboard navigation after Tab.
- Interface pass (not a numbered item): resizable, collapsible side panels in both apps (« / »
  buttons and Ctrl+[ / Ctrl+], drag the inner edge: left 240–520, right 300–640, the drawing area keeps
  at least 40%, snap shut 80 px below the minimum, double-click resets), eased over 180 ms with the
  content sliding rather than re-wrapping; settings `layout.left_width`, `layout.right_width`,
  `layout.left_open`, `layout.right_open` and `app.reduced_motion`. Logic in `gui/panel_layout` and
  `shared/panel-layout.ts` with mirrored tests. Shared design tokens (spacing 4/8/12/16/24, radii
  4/6/8, fonts 12/14/11/18, motion 120/180/240 ms, one ease-out curve), the same buttons, segmented
  controls, underline tabs, stat tiles and cards in both apps, the same section names, a reorganised
  About dialog, and hover, tab and collapse animations. Then: every side-panel category as a
  bordered card that folds with an animated height (`section.<tab>.<id>`, collapse/expand all;
  gui/sections + ui_sections, web shared/sections.ts), double-chevron icon buttons drawn as shapes,
  a status bar along the bottom (state pill, step, speed, input, theme, notices; shared status_bar
  logic with mirrored tests; `app.status_bar`), and a richer palette (deep indigo dark theme, warm
  light theme, card/borderStrong/accent2/canvasEdge/statusBar roles; theme.spec compares the C++ and
  TS tables).
- Toolbar and interface fixes (not a numbered item): an edit toolbar above the graph and grid drawing
  and a `?` shortcut list in every tab; tools, overflow rules, tap-tap edges and all shortcuts are data
  in `gui/toolbar.hpp` and `web/src/app/shared/toolbar.ts`, kept equal by a table hash in both tests.
  The Keys and Edit cards are gone; R makes a new input in every tab. Phone layout from 320 px; native
  file dialogs (`gui/file_dialog`, own thread, no shell); shared playback icons, checkboxes and radio
  buttons (`gui/ui_controls`, `shared/media-icon.ts`); the explanation panel starts with Current step
  and Pseudocode, with Complexity folded; status "Ready" at step 0. Open: try the dialogs on macOS and
  on Linux with a real zenity/kdialog; ideas left: none.
- Marks on the step slider: shared logic in `core/timeline.hpp` and `shared/timeline.ts` with the same
  test table. Only recorded steps are marked; ticks thin out like a ruler (1, 2, 5, 10, ...) and
  breakpoint marks merge below 12 px. The tooltip shows the pseudocode line, not the caption, because
  captions need the state at that step.
- First-run tour: steps as a data table (`gui/tour.cpp`, `shared/tour.ts`) compared by a hash in both
  tests; `app.tour_done` remembers it; it starts by itself only without earlier settings, and panels
  opened for a step never change the saved layout.
- Right-click menu, focus mode and search (not a numbered item). Menu: items, order and enabled rules
  are data (`gui/context_menu`, `shared/context-menu.ts`), compared by a hash over sample states in
  both tests; every action uses the existing edit and undo code. Focus mode: rules in
  `gui/panel_layout` and `shared/panel-layout.ts`, never saved. Search: pure logic in `gui/search` and
  `shared/search.ts` with the same alias, action and query tables; entries come from the registries, so
  a new algorithm is found without extra work. For 4.5: labels are in tables, but the palette's fixed
  texts (placeholder, key hints, "Nothing found") and the focus button's tips are still in the UI code.
- Exports: the web race and benchmark views got the Export section; `--record --motion K` draws each
  step's animation in K frames.
- Also fixed on the way: grid drags could get stuck when the mouse was released over a panel;
  a stale hovered node/edge index in the graph editor could erase past the end of the node list
  (Delete after deleting a node from its popup, or while dragging); `--preset` did nothing for the grid
  tab (it now picks the maze); unknown command-line options were silently ignored.

## Phase 1 (v1.1): robustness and polish

Things that make the existing app more solid before adding features.

| # | Item | Why | Size | Where |
|---|---|---|---|---|
| 1.1 | **done** **Sanitizer CI job** (`-fsanitize=address,undefined`) running all tests on Linux | The dangling reference in the distribution sorts' coroutine (fixed in 896b322) only showed up by luck on GCC 13; ASan reports such bugs on every compiler | S | `.github/workflows/ci.yml`, a `ALGOVIZ_SANITIZE` CMake option |
| 1.2 | **done** **clang-tidy** with `bugprone-*`, `cppcoreguidelines-avoid-reference-coroutine-parameters`, `performance-*` | The second check above flags reference parameters of coroutines at compile time | S | `.clang-tidy`, CI job |
| 1.3 | **done** **Pin clang-format** (e.g. `pip install clang-format==21.*`), reformat once with it, make the CI check blocking | Today the CI formatting job always reports ~115 differences because CLion's clang-format and Ubuntu's disagree | S | `ci.yml`, `Makefile format` |
| 1.4 | **done** **High-DPI scaling**: read the monitor's content scale and scale fonts, panel widths and node sizes | Font and panel sizes are fixed pixels; on a 4K laptop everything is tiny | M | `App::loadFonts`, `theme.hpp`, `graph_mode.cpp` (`NODE_RADIUS`) |
| 1.5 | **done** **Remember settings** between runs: speed, open/closed panels, last tab and algorithm, view toggles, window size | Every start begins from defaults (`IniFilename = nullptr`) | S | a small `settings.ini` next to the user config dir, `App` |
| 1.6 | **done** **About dialog** with the version (from CMake `PROJECT_VERSION`), links and licences (SFML zlib, ImGui MIT) | Users cannot see which version they run; third-party licences should ship with the binaries | S | `configure_file` for a `version.hpp`, `App` |
| 1.7 | **done** **Smoke test of the GUI in CI**: run `algoviz --screenshot` for each tab under `xvfb-run` and check the image is not blank | The GUI code is only built in CI, never run | S | `ci.yml` (Linux), maybe compare against reference images later |
| 1.8 | **done** **Throttle restarts while painting** on the grid: restart the run once when the mouse is released (or at most every 100 ms) instead of after every painted cell | Dragging across a large grid with IDA* or Bellman-Ford selected restarts an expensive run dozens of times per second | S | `GridMode::editCell`, `mouseEvent` |
| 1.9 | **done** **Undo / redo for edits** (grid cells, graph nodes and edges) | A misplaced right-drag or Delete cannot be taken back | M | copy of `Grid`/`Graph` on a stack in `GridMode`/`GraphMode` |
| 1.10 | **done** **Release packaging extras**: icon for the window and the `.exe`, a macOS `.app` bundle, a Linux AppImage, checksums in the release | The downloads are bare executables; macOS users have to allow an unsigned binary | M | `package.yml`, `res/` |
| 1.11 | **Update ImGui** to 1.92+ once ImGui-SFML supports it, and drop `-Wno-deprecated-declarations` | Pinned to ImGui 1.91.9b / ImGui-SFML 3.0; 1.92 brings dynamic font sizes, which helps 1.4 | S | `CMakeLists.txt` |

## Phase 2 (v1.2): understanding the algorithms better

Features that help a learner follow what happens, not just watch it.

| # | Item | Why | Size | Where |
|---|---|---|---|---|
| 2.1 | **done** **Breakpoints on pseudocode lines**: click a line to stop playback there ("run until the next swap" / "until the next merge") | Long runs (merge sort on 500 values) are hard to stop at the interesting moment | M | `Player` (stop predicate), `ui::pseudocode` clickable |
| 2.2 | **done** **Coarse steps**: step by pass / partition / merge / node expansion instead of by single event | Single events are great for detail but slow for the big picture; both levels are useful | M | events get a `group` id (or a "macro step" marker event); `Player::stepGroup` |
| 2.3 | **done** **Call stack panel** for recursive algorithms (merge, quick, stooge, Tarjan, IDA*): show the active `mergeSort(lo, hi)` frames | The range bracket shows only the innermost call | M | a new `Frame` event (push/pop) applied to a stack in the state |
| 2.4 | **done** (sorting and grid races; `Race<State>` in `core/race.hpp`) **Side-by-side / race mode**: the same input run by two or more algorithms in split canvases, played in sync | Comparing bubble vs insertion vs merge sort on the same data is the classic lesson | L | `SortMode` with several players; same for grid searches |
| 2.5 | **done** **Benchmark chart**: comparisons/swaps/visited for n = 8…2000 per algorithm, plotted on log axes next to n, n log n, n² | Turns the counters into the complexity classes from the info panel | M | runs the generators without a GUI (they are already headless), ImGui plot or ImPlot |
| 2.6 | **done** **Sound** (optional): a tone per compare/write, pitch = value | A well-loved feature of sorting visualizers; makes patterns audible | M | SFML Audio (`SFML_BUILD_AUDIO ON`), a synthesizer of short sine buffers |
| 2.7 | **done** **Quiz mode**: pause before a step and ask "which two indices are compared next?" / "which cell is visited next?" | Active recall instead of passive watching | M | uses the recorded history: the next event is the answer |
| 2.8 | **done** (Python) **Real code view**: show the C++ (or Python) implementation next to the pseudocode, with the same line highlighted | Bridges pseudocode and code students write | M | per-algorithm source snippets with a line map in the registries |
| 2.9 | **done** **Floyd-Warshall next-hop matrix and path query**: click a matrix cell to show its shortest path on the graph | The matrix gives distances but not the routes | S | a second matrix in `GraphState`, click handling in `matrixTable()` |
| 2.10 | **done** (GIF and step log; no MP4) **Export**: GIF/MP4 of a run (frames via the existing screenshot path) and a text log of all steps | Useful for slides, reports and sharing | M | `--record` option, `sf::Texture::copyToImage` per frame, an encoder (gif.h) |

## Phase 3 (v1.3): more algorithms

| # | Item | Size | Notes |
|---|---|---|---|
| 3.1 | **done** Sorting: **introsort / pdqsort** (what `std::sort` really does), **block merge sort** (in-place stable), **bead sort**, **sleep sort**, **radix with a selectable base** (2, 10, 16, 256) | M | `src/core/sorts/`; the tracer already covers everything these need |
| 3.2 | **done** Path search: **weighted A\*** (h × w, w slider), **selectable heuristics** (Manhattan, Euclidean, Chebyshev, octile, 0), **bidirectional Dijkstra / A\***, **Theta\*** (any-angle paths), **beam search** | M | `src/core/paths/`; heuristics through `SearchProblem` |
| 3.3 | **done** Dynamic pathfinding: **D\* Lite / LPA\***, where walls can be painted *while* the search runs and the path repairs itself | L | needs events that change the grid during a run; impressive demo |
| 3.4 | **done** Mazes: **Wilson's**, **Aldous-Broder**, **Eller's**, **growing tree**, **sidewinder**, **binary tree**; maze solvers **wall follower** and **dead-end filling**; animate generation as its own run | M | `grid.cpp`; generation as a generator gives step playback for free |
| 3.5 | **done** Graphs: **max flow** (Edmonds-Karp, Dinic) with residual edges, **bipartite matching** (Hopcroft-Karp), **articulation points and bridges**, **Kosaraju** next to Tarjan, **Euler path** (Hierholzer), **greedy / DSatur colouring**, **bipartiteness check**, **TSP heuristics** (nearest neighbour, 2-opt) | L | `src/core/graph_algorithms/`; flow needs edge capacities and a flow label per edge |
| 3.6 | **done** **Grid as a graph source**: run the graph algorithms (MST, SCC) on the grid's cells | S | `Grid` already implements `SearchSpace`; needs edge ids |

## Phase 4 (v2.0): bigger steps

| # | Item | Size | Notes |
|---|---|---|---|
| 4.1 | **done** **Data structures tab**: binary heap, BST / AVL / red-black tree insert and delete with rotations, hash table with chaining and probing, union-find | L | a tree layout view; the event/player core is reused unchanged |
| 4.2 | **done** **Save and load** inputs: arrays, grids and graphs as JSON; share a scenario as a file or a short code | M | a tiny JSON writer/reader; also used for presets and tests |
| 4.3 | **done** **Larger graphs** than 26 nodes: names beyond A–Z, zoom and pan, force-directed layout, import of edge lists | M | `Graph::nodeName`, a view transform in `GraphMode` |
| 4.4 | **done** **Web version** so it runs in a browser without installing | L | done as a TypeScript port of the core with an Angular UI in `web/` instead of WebAssembly; see the note above |
| 4.5 | **Estonian translation** (and a language switch) | M | all UI strings and descriptions through one table; the algorithm texts are the bulk |
| 4.6 | **done** **Accessibility**: a colour-blind-safe palette, a light theme, larger-text option, patterns as well as colours for marks | M | `theme.hpp`, `ui::applyTheme` |

## Internal improvements (any time)

- **done** **Keyframes for seeking**: the `Player` keeps copies of the state at regular steps (at
  most 48; the spacing doubles when they run out), so a seek applies at most one spacing of events.
- **done** **Smaller events**: `Event` is 32 bytes instead of 40 (the pseudocode line is a byte, the
  fields are ordered without padding). A tagged layout could go to 16-24 bytes but would make every
  event type harder to read; not worth it at two million events (64 MB).
- **done** **Animate copies**, not only swaps: a value copied between the array and `aux` flies from
  its source bar to its target bar (`SortMode::Flight`).
- **done** **Shared mode base** (`PlayerMode<State>` in `inc/gui/player_mode.hpp`: player, playback bar, keys,
  breakpoints, counters/step/pseudocode/call stack sections).
- **done** **Split `graph_mode.cpp`** into `graph_mode.cpp` (runs, settings, undo), `graph_mode_editor.cpp`,
  `graph_mode_panels.cpp` and `graph_mode_draw.cpp`, with the shared helpers in `graph_mode_shared.hpp`.
- **done** **Tests for the GUI logic** that does not need a window: `gui_logic_test` (the tabs are built
  as the `algoviz_gui` library) steps through every algorithm in every tab and checks each caption,
  the views and the path query option. Custom-number parsing, settings and the undo history are in
  the core and tested in `editor_test`. Still open: the grid/graph mouse editing itself.
- **done** **Fuzz the core**: `fuzz_test` (random inputs of random sizes through every algorithm with
  the replay/undo/call-stack checks and player seeks); 150 rounds in ctest, 20 000 per compiler every
  night under the sanitizers (`.github/workflows/fuzz.yml`).
- **done** **Documentation**: animated GIFs per tab in the README (`docs/make_gifs.py`) and
  [docs/adding-an-algorithm.md](docs/adding-an-algorithm.md).

## Suggested order

1. Phase 1 items 1.1–1.3 and 1.8 first: cheap, and they protect everything that follows.
2. Then 1.4–1.6 and 1.9 for everyday use, and release **v1.1**.
3. From phase 2, 2.1 + 2.2 (breakpoints, coarse steps) and 2.4 (race mode) give the most teaching
   value; 2.5 (benchmark chart) is a quick win since the generators already run headless.
4. Phase 3 can be done algorithm by algorithm, each with its tests, whenever there is time.
