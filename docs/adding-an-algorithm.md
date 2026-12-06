# Adding an algorithm

Every algorithm is a C++ coroutine that does its real work on a *tracer* and `co_yield`s one event
per step. The app records the events, plays them forward and undoes them backward; the tests check
the result and that the recorded steps replay exactly. Adding an algorithm takes four steps:
the generator, a registry entry, (sometimes) a caption, and the tests. The example below adds a
sorting algorithm; path searches and graph algorithms work the same way with `GraphTracer`.

## 1. Write the generator

Pick the family file in `src/core/sorts/` (or `paths/`, `graph_algorithms/`) and write a function
that takes the tracer and returns `Generator<Event>`. Do every comparison, swap and write through the
tracer, and pass on the event it returns:

```cpp
// src/core/sorts/exchange_sorts.cpp
Generator<Event> bubbleSort(SortTracer& t) {
	int n = t.size();
	for (int i = 0; i < n - 1; i++) {
		t.beginStep();                      // a coarse step ("pass") starts here
		co_yield t.range(0, n - 1 - i, 0);  // last argument: the pseudocode line
		for (int j = 0; j < n - 1 - i; j++) {
			co_yield t.compare(j, j + 1, 3);
			if (t.greater()) {              // the result of the last comparison
				co_yield t.swap(j, j + 1, 4);
			}
		}
		co_yield t.markSorted(n - 1 - i, 5);
	}
	YIELD_FROM(finish(t, 6));               // marks the rest sorted, clears the markers
}
```

Rules that keep it correct:

- **Read data through the tracer** (`t.at(i)`, `t.distanceOf(v)`), never from a copy: the tracer's
  data is what the events describe.
- **Helpers that yield** are generators too; call them with `YIELD_FROM(helper(t, ...))`.
- **Recursion** shows in the call stack panel: `co_yield t.call(kind, a, b, c, line)` when a call
  starts and `co_yield t.ret(line)` before every return, and list the functions in the registry
  entry's `calls`. Deep recursion (quick sort on sorted input) is better as an explicit stack; see
  `quickSort` in `divide_sorts.cpp` for how it still pushes and pops the frames real recursion would.
- **Coroutine pitfalls** (both have bitten this project):
  - Never pass a temporary to a reference parameter of a generator; the generator outlives the
    statement. Pass by value. Clang turns this into an error (`-Wdangling`).
  - Keep values in named local variables rather than temporaries or structured bindings of returned
    objects inside the coroutine body; GCC does not always destroy those in a coroutine frame (see
    `Components::merge` in `graph_algorithms/common.hpp`).
- **One random draw per statement** (`int a = rng.uniform(...); int b = rng.uniform(...);`): the
  order in which function arguments are evaluated differs between GCC and Clang, so
  `f(rng.uniform(), rng.uniform())` gives different runs on different compilers.

## 2. Register it

Add an entry to the family's list at the bottom of the same file:

```cpp
{
    .id = "bubble",                     // stable: used by the tests, settings and --algorithm
    .name = "Bubble sort",
    .family = "Exchange",
    .description = "Walks through the array again and again, swapping neighbours ...",
    .pseudocode = {"for i = 0 to n-2:", ...}, // Event::line indexes into this
    .complexity = {"O(n)", "O(n^2)", "O(n^2)", "O(1)"},
    .stable = true,
    .maxSize = 300,                     // largest input the app offers
    .stepUnit = "pass",                 // what one coarse step is (empty: none)
    .run = bubbleSort,
},
```

The app lists the algorithm from the registry: it needs no other change to appear in the combo box,
the benchmark chart and the races. Set `usesAux` / `usesCounts` (sorting), `usesHeuristic`,
`gridOnly`, `negativeWeights` (paths), or `kind`, `usesMatrix`, `distanceName`, `labelName` (graphs)
so the app shows the right panels and refuses inputs the algorithm cannot handle.

## 3. Captions

The caption above the drawing ("Compare a[3] = 42 with a[4] = 17 → 42 > 17") is written for each
event type in the tab's `captionFor` (`src/gui/sort_mode.cpp`, `grid_mode.cpp`,
`graph_mode_panels.cpp`). An algorithm that only uses existing event types needs nothing here. A new
event type needs a case in `captionFor`, in `apply`/`undo` of the state, and in the drawing.

## 4. Tests

The tests iterate the registries, so a new algorithm is already run by:

- `sort_test` / `path_test` / `graph_test`: correct results on many random inputs (sorted
  permutation, stability; cheapest or fewest-step paths against a reference search; distances, trees
  and components against simple reference implementations), plus replay and undo of every step.
- `fuzz_test`: random inputs of random sizes with the same replay and undo checks.
- `gui_logic_test`: every step of the run has a caption.
- `player_test`: the declared `stepUnit` matches the `beginStep()` calls.

Update the count check at the start of the suite's `main` (e.g. "registry lists all 22 sorting
algorithms") and add checks for anything specific to the new algorithm. Then:

```sh
cmake --build build && ctest --test-dir build --output-on-failure
make format          # clang-format 21.1.8, as in the CI
```

and look at it in the app, or take a screenshot without opening a window by hand:

```sh
build/bin/algoviz --no-settings --screenshot out.png --mode 0 --algorithm bubble --step 120
```
