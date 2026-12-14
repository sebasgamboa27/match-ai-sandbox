#pragma once
#include "sim/vec.h"

namespace masim {

struct Ball {
  Vec3 pos{52.5, 34.0, 0.0};
  Vec3 vel{};
  int owner = -1;       // player id with the ball at their feet, or -1 if loose
  int lastTouch = -1;   // last player id to touch it
  int lastTeam = -1;    // their team

  constexpr bool operator==(const Ball&) const = default;
};

/// One tick of free-ball physics (gravity, quadratic drag, bounce, rolling resistance).
void stepBall(Ball& b);

/// Predicted ball positions for the next `ticks` ticks (free flight; ignores players).
/// Writes up to `ticks` positions into `out` and returns how many it wrote.
int predictBall(const Ball& b, int ticks, Vec3* out);

/// Speed to roll a ground pass so it covers `distance` metres and still has `arrive` m/s left
/// (exact for the rolling model: resistance + quadratic drag).
double groundPassSpeed(double distance, double arrive);
/// Seconds for a ball rolled at `v0` m/s to cover `distance` metres (1e9 if it stops short).
double rollTime(double v0, double distance);

}   // namespace masim
