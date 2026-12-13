#include "ai/evaluate.h"

#include "ai/curves.h"

namespace masim {

double rollTime(double v0, double s) {
  // s = v0 t - a t^2 / 2  =>  t = (v0 - sqrt(v0^2 - 2 a s)) / a
  const double disc = v0 * v0 - 2.0 * kRollDecel * s;
  if (disc < 0.0) return 1e9;
  return (v0 - dm::sqrt(disc)) / kRollDecel;
}

double segDist(Vec2 p, Vec2 a, Vec2 b) {
  const Vec2 ab = b - a;
  const double l2 = len2(ab);
  const double t = l2 > 0.0 ? dm::clamp(dot(p - a, ab) / l2, 0.0, 1.0) : 0.0;
  return dist(p, a + ab * t);
}

PassEval evaluatePass(const View& v, const Player& from, const Player& to) {
  PassEval e;
  e.to = to.id;
  const double d0 = dist(from.pos, to.pos);
  e.target = to.pos + to.vel * dm::clamp(d0 / 14.0, 0.0, 1.2);   // lead the runner
  e.target.x = dm::clamp(e.target.x, 1.0, kPitchLength - 1.0);
  e.target.y = dm::clamp(e.target.y, 1.0, kPitchWidth - 1.0);
  const double d = dist(from.pos, e.target);
  e.speed = groundPassSpeed(d, 8.0);

  // safety: at points along the path, can an opponent get there before the ball?
  double margin = 1e9;
  for (double f : {0.2, 0.4, 0.6, 0.8, 1.0}) {
    const Vec2 q = from.pos + (e.target - from.pos) * f;
    const double ballT = rollTime(e.speed, d * f);
    for (int k = 0; k < kPerTeam; ++k) {
      const Player& o = v.theirsAt(k);
      const double oppT = dm::max(0.0, dist(o.pos, q) - kControlRadius) / o.maxSpeed + 0.2;   // 0.2 s to react
      margin = dm::min(margin, oppT - ballT);
    }
  }
  e.safety = curve::rise(margin, -0.25, 0.6);

  // a lofted ball only has to beat them at the receiver's end
  if (e.safety < 0.45 && d > 18.0) {
    const double flight = dm::clamp(d / 18.0, 1.0, 2.2);
    const double landing = v.nearestOpponentDist(e.target) / 7.5 - flight * 0.35;
    const double loftSafety = curve::rise(landing, -0.2, 0.8) * 0.85;
    if (loftSafety > e.safety) {
      e.lofted = true;
      e.safety = loftSafety;
      e.lift = kGravity * flight / 2.0;
      e.speed = d / flight * 1.06;
    }
  }
  e.progress = curve::rise(v.progress(e.target) - v.progress(from.pos), -15.0, 30.0);
  e.space = curve::rise(v.nearestOpponentDist(e.target), 2.0, 10.0);
  const double reach = curve::close(d, 25.0, 50.0);
  // risk appetite grows towards goal: deep in our half a pass must be safe, in the final third
  // a riskier forward pass is worth it
  const double appetite = curve::rise(v.progress(from.pos), 45.0, 85.0);
  const double risk = e.safety * e.safety * (1.0 - appetite) + e.safety * appetite;
  e.utility = risk * (0.2 + 0.6 * e.progress + 0.2 * e.space) * (0.6 + 0.4 * reach);
  return e;
}

ShotEval evaluateShot(const View& v, const Player& p) {
  ShotEval e;
  const Vec2 goal = v.attackGoal();
  const Player& keeper = v.theirsAt(0);
  const double side = keeper.pos.y < 34.0 ? 1.0 : -1.0;   // far side from the keeper
  e.aim = {goal.x, 34.0 + side * (kGoalHalfWidth - 0.8)};
  const double d = dist(p.pos, goal);
  e.range = curve::close(d, 13.0, 32.0);
  const double lateral = dm::abs(p.pos.y - 34.0) / dm::max(d, 1.0);   // 0 = straight on, 1 = from the byline
  e.angle = 1.0 - curve::rise(lateral, 0.35, 0.95);
  int blockers = 0;
  for (int k = 1; k < kPerTeam; ++k) {
    if (segDist(v.theirsAt(k).pos, p.pos, e.aim) < 1.2) ++blockers;
  }
  e.clear = 1.0 / (1.0 + blockers);
  e.utility = 0.95 * e.range * e.angle * e.clear;
  return e;
}

double spaceAhead(const View& v, const Player& p) {
  const Vec2 fwd = norm(v.attackGoal() - p.pos);
  double best = 30.0;
  for (int k = 0; k < kPerTeam; ++k) {
    const Vec2 d = v.theirsAt(k).pos - p.pos;
    const double l = len(d);
    if (l < 1e-6) return 0.0;
    if (dot(d, fwd) / l > 0.5) best = dm::min(best, l);
  }
  return best;
}

}  // namespace masim
