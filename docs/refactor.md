# From a flat `decide()` to states, utility scores and a behaviour tree

## Before: `FlatBrain::decide()`

[`src/ai/flat_brain.cpp`](../src/ai/flat_brain.cpp) is one function, if/else all the way down:

```cpp
if (p.role == Role::GK) {
  if (p.id == v.owner) { /* nearest open defender, else clear */ }
  else if (v.loose && v.inOwnBox(v.ball()) && chaser == p.id) { /* rush */ }
  else { /* position */ }
} else if (p.id == v.owner) {
  if (goalD < 25.0) { /* shoot */ }
  else if (v.inOwnBox(p.pos) && pressure < 4.0) { /* clear */ }
  else { /* pass score = progress + 10 if lane clear − 20 if not … */ }
} else if (p.id == chaser) { … } else if (p.id == presser) { … } else if (v.theirs && p.role == Role::DEF) { … } …
```

What goes wrong with it:

- **Priorities are hidden in the branch order.** Whether a player presses or marks depends on which `if` comes first, not on how good each option is.
- **Thresholds instead of trade-offs.** Shoot under 25 m, dribble above 4 m of space, pass if score > 5. A shot from 26 m with an open goal never happens. A blocked shot from 24 m always does.
- **Nothing to inspect.** No record of *why* a player did something, only the branch it fell into.
- **Adding a behaviour means threading another branch** through code that every other behaviour also lives in.

## After: `UtilityBrain`

| Piece | File | What it does |
|---|---|---|
| States | [`ai/fsm.h`](../src/ai/fsm.h) | `HoldShape`, `Support`, `Run`, `Receive`, `Chase`, `Press`, `Cover`, `Mark`, `OnBall`, `Keeper`, with an explicit table of legal transitions. An illegal one falls back to `HoldShape` and is flagged in the viewer. |
| Response curves | [`ai/curves.h`](../src/ai/curves.h) | `rise`, `close`, `bump`: turn metres and seconds into 0…1. Polynomials only, so they're deterministic. |
| Measurements | [`ai/evaluate.cpp`](../src/ai/evaluate.cpp) | Pass safety (who reaches the ball's path first), progress, space, shot range, angle and blockers. |
| On the ball | `onBall()` | Scores every pass, shoot, dribble, hold and clear, then picks the best. |
| Defending | `defend()` | Scores press, cover, mark (per opponent) and hold for each player, then assigns greedily: one presser, one cover, one marker per opponent. |
| Attacking | `attack()` | Support (best nearby open spot with a clear lane), run in behind (held level with their last defender), or hold shape. |
| Goalkeeper | [`ai/keeper_bt.cpp`](../src/ai/keeper_bt.cpp) | Behaviour tree: distribute → save line → claim → position. |

### How a pass is scored

```
safety   = rise(margin, −0.25 s, 0.6 s)       margin = earliest opponent arrival − ball arrival, over 5 points on the path
progress = rise(metres gained, −15, 30)
space    = rise(nearest opponent to receiver, 2 m, 10 m)
appetite = rise(how far up the pitch the passer is, 45, 85)     deep: be safe; final third: take risks
risk     = safety² · (1 − appetite) + safety · appetite
utility  = risk · (0.2 + 0.6 · progress + 0.2 · space) · reach
```

A pass that can't be played on the ground is re-scored as a lofted ball. Then only the landing
spot has to be safe.

### Hysteresis

The state a player is already in gets +0.08, so two near-equal options don't make them flicker
between pressing and marking every quarter of a second.

### Determinism is kept

Brains are `const` and stateless. The only memory is `Player::state`/`ref`, which is part of
`MatchState`. Noise comes from `Pcg32(mixSeed(seed, tick, team))`, so a decision depends only on the
match state. Ties in the assignment are broken by slot and state order, never by pointer or hash order.

## Result

Averages over seeds 1–12, ten minutes of match time each (`masim --home A --away B`):

| | Pass completion | Shots / 10 min | On target | Possession |
|---|---|---|---|---|
| flat vs flat | 63% / 62% | 0.1 / 0.4 | 0.1 / 0.4 | 51 / 49 |
| utility vs utility | 87% / 84% | 6.2 / 4.3 | 4.6 / 3.9 | 53 / 47 |
| **utility vs flat** | **86%** / 66% | **8.0** / 0.3 | 6.2 / 0.3 | **87** / 13 |

Utility beat flat 2.7–0.0 on average in the head-to-head.

Over **1,000 matches** (`python3 tools/batch.py --matches 1000`, see [`docs/batch/summary.md`](batch/summary.md)),
utility won 86% of 500 head-to-heads, drew 13% and lost 1%, with 88% pass completion to flat's 66%.
