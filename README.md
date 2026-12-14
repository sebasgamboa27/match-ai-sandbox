# match-ai-sandbox

[![ci](https://github.com/sebasgamboa27/match-ai-sandbox/actions/workflows/ci.yml/badge.svg)](https://github.com/sebasgamboa27/match-ai-sandbox/actions/workflows/ci.yml)

A small, deterministic football match simulation in C++20, for experimenting with match AI.
11 v 11, both teams AI-controlled, 60 Hz movement and physics, decisions 4 times a second.

![The debug viewer during a shot: states, targets, the ball's path and the keeper's behaviour tree switching to "save line"](docs/img/viewer.gif)

- **AI:** per-player state machines chosen by utility scores, greedy press/cover/mark assignment, and a behaviour tree for the goalkeeper. It grew out of a deliberately flat `if/else` brain, which is kept for comparison. → [docs/refactor.md](docs/refactor.md)
- **Deterministic:** identical state hashes with GCC, Clang, MSVC and Apple Clang, on x86-64 and ARM64, and in WebAssembly, checked in CI. → [docs/determinism.md](docs/determinism.md)
- **Tooling:** a Dear ImGui debug viewer (utility bars, behaviour-tree trace, pitch control, replay scrubber), a headless CLI, a batch runner with an HTML report, and tests under ASan/UBSan, clang-tidy and clang-format.
- **Design notes and trade-offs:** [docs/architecture.md](docs/architecture.md)

## Build

Needs CMake 3.25+ and a C++20 compiler (Clang, GCC or MSVC). Dear ImGui and Catch2 are fetched by CMake; the viewer needs SDL2.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/masim --seed 42                         # 10 minutes of match: final hash + stats (JSON)
./build/masim --seed 42 --home utility --away flat   # pit the two brains against each other
./build/masim --seed 42 --ticks 3600 --events   # event log
./build/masim --seed 42 --hash-every 600        # state hash every 10 s (for cross-platform diffs)
```

## Debug viewer

![Debug viewer with the pitch-control map on and a player's utility scores open](docs/img/viewer.png)

```bash
./build/masim_viewer --seed 42      # needs SDL2 (brew install sdl2 / apt install libsdl2-dev)
```

- Every player's state (hold shape, support, press, cover, mark, …), their steering target, and the ball's predicted path.
- Click a player to see their utility scores. The keeper panel shows the behaviour tree: which nodes ran and which passed or failed.
- **Pitch control:** for every 2.5 m cell, which team could get there first.
- Pause, single-step, 0.25×–4× speed, and a replay scrubber. Scrubbing restores the nearest snapshot (every 5 s) and re-simulates, which only works because the sim is deterministic.
- `--start T` fast-forwards T ticks; `--capture N --every K --out dir` renders N frames, K ticks apart, to PPM files (for GIFs) and quits. The GIF above is `--seed 1 --start 300 --capture 150 --every 4 --select 0`.

## Tests

```bash
ctest --test-dir build --output-on-failure
```

CI builds with GCC and Clang (Linux), MSVC (Windows) and Apple Clang (macOS) with warnings as errors, runs the tests, then checks that all four simulate the same five matches to the same state hash every 5 s. It also runs the tests and a full match under AddressSanitizer + UndefinedBehaviorSanitizer, and checks clang-format and clang-tidy (configs in `.clang-format` / `.clang-tidy`).

```bash
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DMASIM_SANITIZE=ON   # sanitizer build
git ls-files '*.cpp' '*.h' | xargs clang-format -i                       # format
```

## In the browser (WebAssembly)

The viewer compiles to WebAssembly unchanged: SDL2 and WebGL 2 via Emscripten, with the same simulation code.

```bash
emcmake cmake -S . -B build-wasm -DCMAKE_BUILD_TYPE=Release -DMASIM_BUILD_TESTS=OFF
cmake --build build-wasm
python3 -m http.server 8000 --bind 127.0.0.1 --directory build-wasm   # open /masim_viewer.html
node build-wasm/masim.js --seed 42                                    # the CLI, in WebAssembly
```

WebAssembly and native produce identical state hashes (checked in CI). `.github/workflows/pages.yml` can publish the web viewer with GitHub Pages; it only runs when started by hand.

## Batch statistics

```bash
python3 tools/batch.py --masim build/masim --matches 1000 --out docs/batch
```

Runs seeded matches in parallel (1,000 ten-minute matches take ~15 s on 10 cores) and writes `results.csv`, `summary.md` and an HTML report with charts. Current numbers: [docs/batch/summary.md](docs/batch/summary.md). Utility AI wins 86% of its matches against the flat brain and loses 1%.

## What's in it

- **Fixed timestep:** `Match::step()` advances exactly 1/60 s. Brains decide every 15 ticks, and straight away after a change of possession.
- **Ball physics:** gravity, quadratic air drag, bounce with restitution, rolling resistance.
- **Steering:** arrive (braking near the target), separation from team-mates, interception: run to where the ball *will be*, using the same ball physics to predict its path.
- **Team shape:** 4-4-2 slots that push up, squeeze and slide with the ball.
- **Contests:** dribbling, tackles, first touch, keepers who catch in their box, restarts (throw-ins, corners, goal kicks).
- **Deterministic:** seeded PCG32, no FMA contraction or fast-math, and no libm transcendentals in the sim (own `sin`/`cos`/`exp`). An FNV-1a hash of the full state is the check: same seed → same hash.

## Roadmap

1. Core sim (fixed tick, physics, steering, shape) and a headless runner ✅
2. Agent AI: flat `decide()`, then a refactor into state machines, utility scoring and a goalkeeper behaviour tree ✅ ([write-up](docs/refactor.md))
3. Debug viewer (Dear ImGui) ✅
4. Determinism across compilers and OSes, checked in CI ✅ ([how](docs/determinism.md))
5. Tests, sanitizers, static analysis, formatting ✅
6. WebAssembly build and a batch-run statistics script ✅
7. Write-up ✅ ([architecture and trade-offs](docs/architecture.md))

Not done: an optional Unity/C# viewer that plays back replay files.
