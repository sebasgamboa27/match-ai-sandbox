# Determinism

The same seed and brains must produce the same match bit for bit, on every compiler and OS.
That is what makes replays, the viewer's scrubber, networked lockstep and reproducible bug
reports possible. `Match::hash()` (FNV-1a over every field of the state) is the check.

## How it's checked

- `tests/determinism_test.cpp`: two runs agree on every tick; snapshot + restore + re-simulate equals running straight through; and golden hashes for fixed seeds.
- **CI** ([`.github/workflows/ci.yml`](../.github/workflows/ci.yml)) builds with GCC and Clang on Linux x86-64, MSVC on Windows and Apple Clang on macOS (arm64). It runs five seeded matches on each and writes a hash every 5 s of match time. A final job fails if any platform's list differs.
- **WebAssembly:** CI also builds the CLI with Emscripten, runs it under Node, and checks its hash trace equals the native one.

## The pitfalls, and what this code does about each

| Pitfall | Why it breaks determinism | Here |
|---|---|---|
| **FMA contraction** | Compilers may fuse `a*b + c` into one fused multiply-add, which rounds once instead of twice. ARM64 Clang does it by default; x86 without `-march` doesn't. | `-ffp-contract=off` (GCC/Clang). MSVC `/fp:precise` doesn't contract unless `/fp:contract` is given. |
| **Fast-math** | Allows reassociation, reciprocal approximations, flushing denormals. | Never enabled (`-fno-fast-math`, `/fp:precise`). |
| **libm transcendentals** | `std::sin`, `cos`, `exp`, `pow`, `atan2` come from each platform's libm. IEEE-754 doesn't require them to be correctly rounded, and glibc, MSVC and Apple's libm differ in the last bits. | The sim uses its own `dm::sin/cos/exp` (`src/sim/dmath.cpp`), built from `+ − × ÷` only. `std::sqrt` is fine: IEEE-754 requires it correctly rounded. |
| **x87 extended precision** | 32-bit x86 builds can keep intermediates in 80-bit registers. | 64-bit targets only (SSE2/NEON/WASM use plain doubles). |
| **Unordered containers** | `std::unordered_map` iteration order depends on the implementation and hash seed. | The sim only uses `std::array` and `std::vector` in fixed index order. |
| **Sort stability and ties** | `std::sort` with ties can order equal elements differently across standard libraries. | Comparators break every tie (score, then slot, then state), and `std::stable_sort` is used where it matters. |
| **Uninitialised memory** | Reading it gives whatever was there. | Every field has a default member initialiser. ASan and UBSan run in CI (`MASIM_SANITIZE`). |
| **Randomness** | `rand()` and `std::uniform_real_distribution` vary by standard library. | PCG32 with integer maths only. The "normal" noise is a sum of 12 uniforms, not Box–Muller (that would need `log` and `cos`). Brains get their own stream from `mixSeed(seed, tick, team)` and never touch the sim's. |
| **Threads** | Thread scheduling changes the order of operations. | The sim is single-threaded. |
| **Wall-clock time** | Frame times vary per run. | The sim only knows ticks. The viewer runs as many fixed ticks as real time allows. |
| **Order of updates** | If team 1's brain could see team 0's fresh decisions, the result would depend on who runs first. | Both brains decide from the same state, then all intents are applied. Movement is computed for everyone, then integrated. |
| **Endianness / output** | Printing floats can round differently; byte order differs. | Hashes are over integer bit patterns fed in a fixed byte order, printed as hex. |

## Remaining caveats

- Compile-time constant folding (`-1.0 / 6.0`) is correctly rounded by every compiler tested here, but that's an observed fact, not a language guarantee.
- If a future change calls a `<cmath>` transcendental inside `src/sim` or `src/ai`, the golden-hash test will usually catch it on some platform, but not necessarily on all of them. Use `dm::`.
