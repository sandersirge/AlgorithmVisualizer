# Algorithm Visualizer for the web

The browser version of [Algorithm Visualizer](../README.md): sorting, grid path searches and graph
algorithms, step by step, with the same algorithms, pseudocode, captions, breakpoints, coarse steps,
call stack and quiz as the desktop app.

## Run

Needs Node.js 24 or newer.

```sh
npm ci
npm start                    # dev server at http://localhost:4200
npx ng test --watch=false    # unit tests (vitest)
npx ng build                 # production build in dist/algoviz-web/browser
npx prettier --check "src/**/*.{ts,html,scss}"
```

## Layout

| Folder | What |
|---|---|
| `src/app/core` | The algorithms and the playback engine, ported from `src/core` (no Angular in here) |
| `src/app/core/sorts`, `paths`, `graph-algorithms` | One file per C++ file of the desktop app |
| `src/app/shared` | The run controller (player + requestAnimationFrame + quiz), playback bar, panels, canvas, export |
| `src/app/sorting`, `grid`, `graph` | The three tabs: a page component and a canvas renderer each; the sorting tab's race and benchmark and the grid tab's race as models next to them |

Algorithms are generator functions that `yield` one event per step (`yield*` where the C++ code uses
`YIELD_FROM`). The player pulls them lazily, records the events in typed arrays, and steps back by
undoing events, with keyframes for fast seeking, exactly as in the desktop app. The random numbers
are the same SplitMix64, so a seed gives the same array, maze or graph in both versions.

The renderers keep a little state between frames to animate what changed: a step's animation runs
for at most 320 ms (shorter at high speeds), and jumps (seeks, coarse steps) land at once.

## Same as the desktop app

`src/app/core/parity.spec.ts` runs every algorithm on fixed inputs and compares the number of events
and a hash of them with `parity-fixture.ts`, which `tests/parity_test.cpp` writes from the C++ runs
(and checks the C++ runs against). If an algorithm changes on purpose, change it in both versions and
regenerate the fixture: `build/bin/parity_test web/src/app/core/parity-fixture.ts --write`.

Settings are saved in localStorage with the desktop app's keys (`sort.algorithm`, `race.speed`, ...).
The address takes the desktop command line options: `#/sorting?algorithm=quick&view=race&step=120`,
`#/grid?preset=3&seed=9`, `#/graph?algorithm=floyd_warshall&query=A,AB&zoom=2&layout=on`,
`#/structures?algorithm=avl&ops=insert%201%202%203`, `code=python` (the Python view), any settings
key (`?grid.columns=60`) and `no-settings`.

The page options also take `?section.grid.maze=closed` (fold a side-panel card),
`?layout.right_width=520`, `?app.status_bar=off`, `?focus=on` (focus mode), `?tour=on`, `?tour=N` or `?tour=off` (the first-run tour) and `?search=TEXT` (the open
search).

Every page has a Scenario section: *Save scenario* downloads the input as JSON, *Copy code* copies
the short code, and *Open file…*, the code or link field and *Paste JSON* load one (desktop files and
codes work too). *Copy link* adds `scenario=<code>`, so a link carries an edited grid or graph;
opening it loads the scenario after the saved settings. The JSON text, the codes and the messages
match the desktop app's (`core/scenario.spec.ts` and `tests/scenario_test.cpp` expect the same
ones).

The Python snippets come from `../code/*.py`: after editing one, run `npm run code` to regenerate
`src/app/core/code-snippets.ts` (the desktop `code_test` fails while the two differ).
