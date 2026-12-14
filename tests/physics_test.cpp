// Deterministic maths, RNG, ball physics, steering and team shape.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

#include "sim/ball.h"
#include "sim/formation.h"
#include "sim/rng.h"
#include "sim/steering.h"

using namespace masim;
using Catch::Approx;

TEST_CASE("dm::sin, dm::cos and dm::exp match <cmath> closely") {
  for (double x = -20.0; x <= 20.0; x += 0.137) {
    REQUIRE(std::abs(dm::sin(x) - std::sin(x)) < 1e-9);
    REQUIRE(std::abs(dm::cos(x) - std::cos(x)) < 1e-9);
  }
  for (double x = -12.0; x <= 6.0; x += 0.093) REQUIRE(std::abs(dm::exp(x) / std::exp(x) - 1.0) < 1e-12);
  REQUIRE(dm::round(2.5) == 3.0);
  REQUIRE(dm::round(-2.5) == -3.0);
}

TEST_CASE("PCG32 is reproducible and in range") {
  Pcg32 a(123), b(123), c(124);
  bool differs = false;
  double sum = 0.0;
  for (int i = 0; i < 10000; ++i) {
    const double x = a.uniform();
    REQUIRE(x == b.uniform());
    REQUIRE(x >= 0.0);
    REQUIRE(x < 1.0);
    differs = differs || x != c.uniform();
  }
  Pcg32 g(9);
  for (int i = 0; i < 10000; ++i) sum += g.gauss();
  REQUIRE(differs);
  REQUIRE(std::abs(sum / 10000.0) < 0.05);
}

TEST_CASE("a rolling ball stops where the drag + resistance model says") {
  Ball b;
  b.pos = {10.0, 34.0, 0.0};
  b.vel = {10.0, 0.0, 0.0};
  int ticks = 0;
  while (len(b.vel) > 0.0 && ticks < 60 * 30) {
    stepBall(b);
    ++ticks;
  }
  REQUIRE(len(b.vel) == 0.0);
  // decel = a + k v^2  =>  stopping distance = ln(1 + k v0^2 / a) / 2k
  const double expected = std::log(1.0 + kAirDrag * 100.0 / kRollDecel) / (2.0 * kAirDrag);
  REQUIRE(b.pos.x - 10.0 == Approx(expected).epsilon(0.03));
}

TEST_CASE("a lofted ball comes down, bounces lower and ends up rolling") {
  Ball b;
  b.vel = {12.0, 0.0, 8.0};
  double peak = 0.0, secondPeak = 0.0;
  int bounces = 0;
  for (int i = 0; i < 60 * 8; ++i) {
    const double vzBefore = b.vel.z;
    stepBall(b);
    if (bounces == 0) peak = std::max(peak, b.pos.z);
    if (bounces == 1) secondPeak = std::max(secondPeak, b.pos.z);
    if (vzBefore < 0.0 && b.vel.z > 0.0) ++bounces;
  }
  REQUIRE(bounces >= 1);
  REQUIRE(peak > 2.5);
  REQUIRE(secondPeak < peak * 0.5);
  REQUIRE(b.pos.z == 0.0);
}

TEST_CASE("predictBall is exactly the ball's own future") {
  Ball b;
  b.vel = {14.0, -3.0, 5.0};
  std::array<Vec3, 120> pred{};
  predictBall(b, 120, pred.data());
  for (int i = 0; i < 120; ++i) {
    stepBall(b);
    REQUIRE(b.pos == pred[static_cast<std::size_t>(i)]);
  }
}

TEST_CASE("groundPassSpeed gets the ball there with roughly the speed asked for") {
  for (double d : {8.0, 15.0, 25.0, 35.0}) {
    Ball b;
    b.pos = {0.0, 34.0, 0.0};
    b.vel = {groundPassSpeed(d, 8.0), 0.0, 0.0};
    int t = 0;
    while (b.pos.x < d) {
      stepBall(b);
      ++t;
    }
    REQUIRE(len(b.vel) == Approx(8.0).epsilon(0.03));
    REQUIRE(rollTime(groundPassSpeed(d, 8.0), d) == Approx(t * kDt).margin(kDt));
  }
}

TEST_CASE("arrive steering reaches the target without overshooting far, and respects top speed") {
  Player p;
  p.pos = {10.0, 10.0};
  p.maxSpeed = 7.5;
  p.accel = 6.0;
  const Vec2 target{40.0, 30.0};
  double maxSpeed = 0.0, closest = 1e9;
  for (int i = 0; i < 60 * 12; ++i) {
    integrate(p, arriveVelocity(p, target, 1.0), {});
    maxSpeed = std::max(maxSpeed, len(p.vel));
    closest = std::min(closest, dist(p.pos, target));
  }
  REQUIRE(maxSpeed <= p.maxSpeed + 1e-9);
  REQUIRE(dist(p.pos, target) < 0.5);
  REQUIRE(closest < 0.5);
}

TEST_CASE("an interception the player can make is one he can actually run to in time") {
  Ball b;
  b.pos = {30.0, 10.0, 0.0};
  b.vel = {0.0, 9.0, 0.0};
  std::array<Vec3, 180> pred{};
  predictBall(b, 180, pred.data());
  Player p;
  p.pos = {40.0, 30.0};
  p.maxSpeed = 7.5;
  const Intercept it = interceptBall(p, pred.data(), 180);
  REQUIRE(it.reachable);
  REQUIRE(dist(p.pos, it.point) <= p.maxSpeed * it.ticks * kDt + 0.6 + 1e-9);
}

TEST_CASE("team shape is mirror-symmetric between the two teams") {
  const auto mirror = [](Vec2 v) { return Vec2{kPitchLength - v.x, kPitchWidth - v.y}; };
  for (const Vec2 ball : {Vec2{20.0, 10.0}, Vec2{52.5, 34.0}, Vec2{80.0, 60.0}}) {
    for (int slot = 0; slot < kPerTeam; ++slot) {
      for (const bool poss : {true, false}) {
        const Vec2 a = shapeSlot(0, slot, ball, poss), b = shapeSlot(1, slot, mirror(ball), poss);
        REQUIRE(a.x == Approx(mirror(b).x));
        REQUIRE(a.y == Approx(mirror(b).y));
      }
    }
  }
}
