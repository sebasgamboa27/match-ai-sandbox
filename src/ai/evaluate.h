#pragma once
// Measurements the utility brain turns into scores.
#include "ai/view.h"

namespace masim {

struct PassEval {
  int to = -1;
  Vec2 target{};      // where the ball is played (leads a moving receiver)
  double speed = 0.0;
  double lift = 0.0;
  bool lofted = false;
  double safety = 0.0;    // 0..1: 1 = no opponent can reach the ball's path in time
  double progress = 0.0;  // 0..1: how far it moves the ball up the pitch
  double space = 0.0;     // 0..1: room around the receiver
  double utility = 0.0;
};

struct ShotEval {
  Vec2 aim{};
  double range = 0.0;   // 0..1, falls with distance
  double angle = 0.0;   // 0..1, falls as the angle narrows
  double clear = 0.0;   // 0..1, falls with bodies in the way
  double utility = 0.0;
};

/// Seconds for a rolling ball kicked at `v0` m/s to cover `s` metres (inf if it stops short).
double rollTime(double v0, double s);
/// Shortest distance from `p` to segment a-b.
double segDist(Vec2 p, Vec2 a, Vec2 b);

PassEval evaluatePass(const View& v, const Player& from, const Player& to);
ShotEval evaluateShot(const View& v, const Player& p);
/// Space in front of `p` towards the goal: distance to the nearest opponent in a 60° cone.
double spaceAhead(const View& v, const Player& p);

}  // namespace masim
