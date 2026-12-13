#pragma once
#include <array>

#include "sim/ball.h"
#include "sim/config.h"
#include "sim/player.h"

namespace masim {

/// Arrive: desired velocity towards `target`, slowing down inside kSlowRadius.
Vec2 arriveVelocity(const Player& p, Vec2 target, double speedScale);

/// Push away from team-mates closer than kSeparationRadius (keeps players from stacking).
Vec2 separation(const Player& p, const std::array<Player, kPlayers>& all);

/// Accelerate towards `desired` (limited by accel), add `push`, clamp to top speed, integrate.
void integrate(Player& p, Vec2 desired, Vec2 push);

/// Where and when `p` can first reach the ball if it keeps rolling/flying freely.
struct Intercept {
  Vec2 point{};
  int ticks = 0;     // ticks from now
  bool reachable = false;
};
Intercept interceptBall(const Player& p, const Vec3* predicted, int count);

/// Time (s) for a player to run to `point` at top speed (straight line, ignores turning).
double timeToReach(const Player& p, Vec2 point);

}  // namespace masim
