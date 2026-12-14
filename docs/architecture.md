# Architecture and design trade-offs

## One tick

```mermaid
flowchart LR
  A[Match::step] --> B{decision tick?<br/>every 15 ticks, or<br/>possession changed}
  B -- yes --> C[Brain team 0] & D[Brain team 1]
  C --> E[apply intents<br/>both teams at once]
  D --> E
  B -- no --> F
  E --> F[act: ball carrier kicks<br/>pass / shoot / clear]
  F --> G[move: arrive, chase,<br/>separation, integrate]
  G --> H[ball: carried, or<br/>free-flight physics]
  H --> I[contest: tackles]
  I --> J[control: who takes<br/>a loose ball]
  J --> K[goal / out of play<br/>restarts]
  K --> L[stats, tick + 1]
```

Everything a match is lives in one plain value type, `MatchState`: players, ball, the RNG, stats
and the pass in flight. Copy it to snapshot, assign it to restore. The viewer's scrubber and the
snapshot test depend on exactly that.

| Layer | Where | Rate |
|---|---|---|
| Physics & steering | `src/sim/ball.cpp`, `steering.cpp`, `match.cpp` | every tick (60 Hz) |
| Decisions | `src/ai/*` (a `Brain` per team) | 4 Hz, and immediately after a change of possession |
| Rendering & tools | `apps/viewer`, `apps/cli`, `tools/batch.py` | outside the sim |

## Trade-offs

**Brains are stateless functions of the match state.** `Brain::decide()` is `const` and gets
only `MatchState`. The little memory a brain needs (current FSM state, who I'm marking) lives on
`Player`, inside the state. Restoring a snapshot then restores the AI exactly, and every decision
can be unit-tested from a hand-built state. The cost is recomputing views (ball prediction,
interception times) at each decision. At 4 Hz that's cheap: a full ten-minute match simulates in
about 0.15 s.

**Fast movement, slower thinking.** Steering runs at 60 Hz and decisions at 4 Hz, which also
models reaction time. The first version had chasers re-aim only when they "thought", 4 times a
second. A trace (`masim --trace`) showed the ball loose most of the time, rolling past players
who were braking towards where it *used* to be. So interception moved down into the 60 Hz
steering layer: `Intent::chase` re-aims at the predicted intercept point every tick. The brain
decides *who* chases; steering decides *where*.

**Utility + greedy assignment, not optimal matching.** Defenders score press / cover / mark /
hold, and the best (player, action) pairs are taken greedily under simple rules (one presser,
one cover, one marker per opponent). An optimal assignment (Hungarian algorithm) would sometimes
do better. Greedy is O(n log n), easy to explain in the viewer ("he pressed because 0.93 beat
everything else"), and deterministic with explicit tie-breaks.

**A behaviour tree only where it fits.** The keeper's logic is a priority list of guarded
actions (have the ball? shot coming? loose ball in my box? otherwise position), which a tree reads
naturally and traces well. Outfield choices compare many options against each other (eleven
passes, a shot, a dribble), which is what utility scoring is for. Forcing either shape onto the
other would have made it worse.

**Floats with strict rules, not fixed-point.** Fixed-point maths is deterministic by
construction, but it makes physics code harder to read and write. This project keeps `double`
and rules out each source of divergence instead (see [determinism.md](determinism.md)). CI proves it
on four compilers, three OSes, two CPU architectures and WebAssembly.

**The flat brain stays.** `FlatBrain` is kept as the "before" of the refactor and as a baseline
opponent, so every AI change can be measured (`tools/batch.py`).

## Lessons from building it

- A unit test for pass speeds caught a physics gap: `groundPassSpeed` ignored air drag, so passes arrived weaker than intended. Fixed with the exact solution of the drag + resistance model. The golden hashes moved, on purpose, and the commit says so.
- clang-tidy found a missing `<string>` include that only broke the viewer on libc++. CI on four toolchains is what makes that kind of thing visible.
- Golden hashes are a strict but useful contract: every deliberate change to the sim updates them in the same commit, and an unexpected change on one platform only is a determinism bug.

## Simplifications (known)

- No offside law, fouls or cards. Throw-ins, corners and goal kicks are "the right team gets the ball there".
- Tackles are a per-tick probability by distance. There is no body orientation or skill per player beyond top speed and acceleration.
- No player stamina, substitutions or tactics changes during a match.
