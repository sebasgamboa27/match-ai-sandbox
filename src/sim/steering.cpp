#include "sim/steering.h"

namespace masim {

Vec2 arriveVelocity(const Player& p, Vec2 target, double speedScale) {
  const Vec2 d = target - p.pos;
  const double l = len(d);
  if (l < 1e-6) return {};
  const double sp = p.maxSpeed * speedScale * dm::min(1.0, l / kSlowRadius);
  return d * (sp / l);
}

Vec2 separation(const Player& p, const std::array<Player, kPlayers>& all) {
  Vec2 push{};
  for (const Player& q : all) {
    if (q.id == p.id || q.team != p.team) continue;
    const Vec2 d = p.pos - q.pos;
    const double l = len(d);
    if (l < kSeparationRadius && l > 1e-6) push += d * ((kSeparationRadius - l) / l * kSeparationGain);
  }
  return push;
}

void integrate(Player& p, Vec2 desired, Vec2 push) {
  const Vec2 steer = clampLen(desired - p.vel, p.accel * kDt);
  p.vel += steer + push * kDt;
  p.vel = clampLen(p.vel, p.maxSpeed);
  p.pos += p.vel * kDt;
  p.pos.x = dm::clamp(p.pos.x, -3.0, kPitchLength + 3.0);
  p.pos.y = dm::clamp(p.pos.y, -3.0, kPitchWidth + 3.0);
  if (len2(p.vel) > 0.25) p.facing = norm(p.vel);
}

double timeToReach(const Player& p, Vec2 point) { return dist(p.pos, point) / p.maxSpeed; }

Intercept interceptBall(const Player& p, const Vec3* predicted, int count) {
  constexpr double reach = 0.6;
  for (int i = 0; i < count; ++i) {
    const Vec3& b = predicted[i];
    if (b.z > kControlHeight) continue;
    const double t = static_cast<double>(i + 1) * kDt;
    if (dist(p.pos, b.xy()) <= p.maxSpeed * t + reach) return {b.xy(), i + 1, true};
  }
  return {predicted[count - 1].xy(), count, false};
}

}   // namespace masim
