#include "sim/ball.h"

#include "sim/config.h"

namespace masim {

void stepBall(Ball& b) {
  Vec3& v = b.vel;
  Vec3& p = b.pos;
  if (p.z > 0.0 || v.z > 0.0) {
    // in the air: gravity + quadratic drag
    const double s = len(v);
    const double k = -kAirDrag * s * kDt;
    v.x += v.x * k;
    v.y += v.y * k;
    v.z += v.z * k - kGravity * kDt;
    p.x += v.x * kDt;
    p.y += v.y * kDt;
    p.z += v.z * kDt;
    if (p.z <= 0.0) {
      p.z = 0.0;
      if (-v.z > kStopBounce) {
        v.z = -v.z * kRestitution;
        v.x *= kBounceGrip;
        v.y *= kBounceGrip;
      } else {
        v.z = 0.0;
      }
    }
  } else {
    // rolling: constant rolling resistance + a little drag
    const Vec2 h = v.xy();
    const double s = len(h);
    if (s > 0.0) {
      const double ns = dm::max(0.0, s - kRollDecel * kDt - kAirDrag * s * s * kDt);
      v.x = h.x * (ns / s);
      v.y = h.y * (ns / s);
    }
    p.x += v.x * kDt;
    p.y += v.y * kDt;
  }
}

int predictBall(const Ball& b, int ticks, Vec3* out) {
  Ball c = b;
  c.owner = -1;
  for (int i = 0; i < ticks; ++i) {
    stepBall(c);
    out[i] = c.pos;
  }
  return ticks;
}

double groundPassSpeed(double distance, double arrive) {
  // v0^2 = v1^2 + 2 a d  (rolling resistance only; drag is small at pass speeds)
  return dm::sqrt(arrive * arrive + 2.0 * kRollDecel * distance) * 1.04;
}

}  // namespace masim
