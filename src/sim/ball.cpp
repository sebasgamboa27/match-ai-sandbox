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
  // Rolling deceleration is a + k v^2, so v^2 along the ground obeys d(v^2)/ds = -2 (a + k v^2):
  //   v^2(s) = (v0^2 + a/k) e^(-2 k s) - a/k   =>   v0^2 = (v1^2 + a/k) e^(2 k s) - a/k
  const double ak = kRollDecel / kAirDrag;
  return dm::sqrt((arrive * arrive + ak) * dm::exp(2.0 * kAirDrag * distance) - ak);
}

double rollTime(double v0, double distance) {
  // step the same model stepBall() uses, so the estimate matches the real ball exactly
  double v = v0, s = 0.0;
  for (int i = 1; i <= 10 * kHz; ++i) {
    v = dm::max(0.0, v - kRollDecel * kDt - kAirDrag * v * v * kDt);
    s += v * kDt;
    if (s >= distance) return static_cast<double>(i) * kDt;
    if (v <= 0.0) break;
  }
  return 1e9;
}

}   // namespace masim
