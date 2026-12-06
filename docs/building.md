# Building and running

Every way to build, run and test the app: **CMake**, the **Makefile** wrapper and **CLion**, on
Windows (MSYS2), Linux/WSL and macOS. Commands run from the project root.

- [1. Install the tools](#1-install-the-tools)
- [2. Build with CMake](#2-build-with-cmake)
- [3. The Makefile wrapper](#3-the-makefile-wrapper)
- [4. CLion](#4-clion)
- [5. Format and check the code](#5-format-and-check-the-code)
- [6. Continuous integration, packages and releases](#6-continuous-integration-packages-and-releases)
- [7. Troubleshooting](#7-troubleshooting)

## 1. Install the tools

You need CMake 3.28 or newer, Ninja (or make) and a C++23 compiler: GCC 13+, Clang 17+ or
Apple Clang 15+, or MSVC 19.38+. SFML 3.1 is used when it is installed and downloaded and built
otherwise. Dear ImGui and ImGui-SFML are always downloaded by CMake (first configure only).

### Windows (MSYS2)

```shell
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,gdb,cmake,ninja,make,pkgconf,sfml}
```

Add `C:\msys64\ucrt64\bin` to your user PATH so PowerShell and CLion find the compiler and the
SFML DLLs.

### Linux and WSL (Ubuntu/Debian)

```shell
sudo apt install build-essential cmake ninja-build pkg-config gdb \
  libxrandr-dev libxcursor-dev libxi-dev libudev-dev libfreetype-dev libharfbuzz-dev libgl1-mesa-dev libegl1-mesa-dev
```

The X11/OpenGL/FreeType/HarfBuzz packages are what SFML needs when CMake builds it (no Ubuntu release ships
SFML 3.1 yet). The app needs a display; under WSL use WSLg (Windows 11).

### macOS

```shell
brew install cmake ninja sfml
```

## 2. Build with CMake

```shell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
build/bin/algoviz
```

Targets: `algoviz` (the app), `algoviz_core` (algorithms, no graphics), and the tests
`sort_test`, `player_test`, `path_test`, `graph_test`, `editor_test`, `benchmark_test`.

| Option | Default | Meaning |
|---|---|---|
| `ALGOVIZ_BUILD_GUI` | `ON` | `OFF` builds only the algorithms and the tests (no SFML or ImGui needed) |
| `ALGOVIZ_FETCH_SFML` | `ON` | download and build SFML 3.1 when it is not installed |
| `ALGOVIZ_MACOS_BUNDLE` | `OFF` | macOS: build `bin/Algorithm Visualizer.app` (icon, Info.plist) instead of `bin/algoviz` |
| `ALGOVIZ_SANITIZE` | `OFF` | build with AddressSanitizer + UndefinedBehaviorSanitizer and libstdc++ bounds checks (GCC/Clang on Linux and macOS; `/fsanitize=address` with MSVC) |
| `BUILD_TESTING` | `ON` | build the tests |

With Clang, `-Wdangling` is an error: `Generator` (in `inc/core/generator.hpp`) is marked
`[[clang::coro_lifetimebound]]`, so passing a temporary to a reference parameter of an algorithm's
coroutine does not compile. A function or lambda that returns a `Generator` without being a coroutine
itself needs `ALGOVIZ_CORO_WRAPPER` (see the tests).

### Screenshots from the command line

```shell
build/bin/algoviz --screenshot out.png --mode 2 --preset 3 --algorithm floyd_warshall --step 60
```

`--mode` 0 sorting, 1 grid, 2 graph; `--preset` a graph preset or grid maze by index; `--hide`
`left`, `right` or `both` collapses the side panels; `--option query=E,J` selects a graph distance matrix entry; `--step` jumps to a step; `--view benchmark` measures and shows the sorting tab's benchmark chart; `--scale 1.5` draws at an
interface scale of 150% (screenshots use 100% unless asked). The ids are in
`src/core/sorts`, `src/core/paths` and `src/core/graph_algorithms`. Screenshots always start from
the defaults, never from saved settings. `algoviz --help` lists every option.

### GUI smoke test

`tests/gui_smoke.py` takes a screenshot of every tab and checks that each picture shows something
(Python 3, standard library only). The CI runs it on Linux under a virtual display:

```shell
python3 tests/gui_smoke.py build/bin/algoviz screenshots           # with a display
xvfb-run -a -s "-screen 0 1920x1080x24" python3 tests/gui_smoke.py build/bin/algoviz screenshots
```

## 3. The Makefile wrapper

`make` calls CMake for you:

| Command | Does |
|---|---|
| `make` | configure (first time) and build into `build/` |
| `make run` | build and start the app |
| `make test` | build and run the tests |
| `make format` | clang-format every source file |
| `make format-check` | report formatting differences without changing anything |
| `make sanitize` | build and test with sanitizers in `build-sanitize/` (GCC or Clang) |
| `make tidy` | clang-tidy on the core and the tests |
| `make clean` | delete `build/` |

`make BUILD_TYPE=Debug` and `make BUILD_DIR=build-wsl` change the build type and folder.

## 4. CLion

Open the folder as a CMake project. On Windows choose the **MSYS2 UCRT64** toolchain (Settings →
Build, Execution, Deployment → Toolchains). Both the CMake bundled with CLion and MSYS2's own CMake
work. Run the **algoviz** configuration for the app and the test targets (or CTest) for the tests.

## 5. Format and check the code

The style is in `.clang-format` (LLVM based, tabs, 110 columns). Versions of clang-format differ in
small details, so the CI uses **clang-format 21.1.8** and fails on any difference. Install the same
version and format from a terminal:

```shell
pip install clang-format==21.1.8    # or: pipx install clang-format==21.1.8
make format
```

CLion's bundled clang-format may format a few lines differently; point CLion at the pinned one
(Settings → Editor → Code Style → ClangFormat) or run `make format` before committing.

Static analysis: `.clang-tidy` enables the `bugprone-*` and `performance-*` checks for the core and
the tests (CI: clang-tidy 21.1.6, `pip install clang-tidy==21.1.6`). Run it on a build folder that
has `compile_commands.json` (every CMake build folder here does):

```shell
make tidy BUILD_DIR=build
```

Sanitizers: `make sanitize` (or configure with `-DALGOVIZ_SANITIZE=ON`) runs every test under
AddressSanitizer and UndefinedBehaviorSanitizer. MinGW has no AddressSanitizer; on Windows use WSL.

## 6. Continuous integration, packages and releases

- **CI** (`.github/workflows/ci.yml`): builds and tests on Ubuntu 24.04 and 26.04, Windows
  (MSYS2 UCRT64) and macOS, takes screenshots of every tab under a virtual display (GUI smoke test),
  builds the core alone, runs the tests with sanitizers (GCC and Clang), runs clang-tidy and checks
  the formatting.
- **Package** (`package.yml`): builds downloads with SFML linked statically (and on Windows the
  compiler runtime too), so `algoviz.exe` runs without any DLLs next to it. Start it by hand under
  *Actions → Package → Run workflow*; the archives appear as artifacts of the run.
- The downloads: Windows `algoviz.exe` (with its icon and version information) in a zip; Linux the
  program in a tar.gz and an AppImage (made with linuxdeploy); macOS `Algorithm Visualizer.app` (an
  ad-hoc signed bundle, configured with `-DALGOVIZ_MACOS_BUNDLE=ON`) in a zip. Each contains the README
  and a `licenses` folder with the licence texts of the libraries linked into it (SFML, FreeType,
  HarfBuzz, SheenBidi, Dear ImGui, ImGui-SFML).
- The icon is drawn by `res/make_icons.py` (Python, standard library only), which writes
  `res/algoviz.png`, `algoviz-128.png`, `algoviz.ico` and `algoviz.icns`; run it again after changing
  the drawing. CMake compiles the icon into the program (a Windows resource, PNG bytes elsewhere).
- **Release** (`release.yml`): pushing a version tag builds the packages and publishes a GitHub
  release with them and a `SHA256SUMS.txt` (check a download with `sha256sum -c SHA256SUMS.txt
  --ignore-missing`):

```shell
git tag -s v1.2.0 -m "Algorithm Visualizer 1.2.0"
git push origin v1.2.0
```

## 7. Troubleshooting

- **`Could NOT find Freetype` with the CMake bundled with CLion**: fixed in `CMakeLists.txt`
  (ImGui-SFML reuses the SFML targets instead of searching again). If an old build folder still
  fails, delete it and reload.
- **`ld: cannot open output file algoviz.exe: Permission denied`**: the app is still running;
  close it and build again.
- **The app starts with odd settings**: delete the settings file shown in the About dialog (F1), or
  start once with `algoviz --no-settings`.
- **The app starts without text or with small boxes instead of arrows**: it loads system fonts
  (Segoe UI and Consolas on Windows, SF and Menlo on macOS, DejaVu on Linux) and falls back to
  ImGui's built-in font when they are missing; install `fonts-dejavu` on Linux.
