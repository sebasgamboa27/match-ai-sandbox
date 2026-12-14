#pragma once
// 2D/3D vectors in pitch metres. x runs along the pitch (0..105), y across (0..68), z up.
#include "sim/dmath.h"

namespace masim {

struct Vec2 {
  double x = 0.0;
  double y = 0.0;

  constexpr Vec2 operator+(Vec2 o) const { return {x + o.x, y + o.y}; }
  constexpr Vec2 operator-(Vec2 o) const { return {x - o.x, y - o.y}; }
  constexpr Vec2 operator*(double s) const { return {x * s, y * s}; }
  constexpr Vec2 operator/(double s) const { return {x / s, y / s}; }
  constexpr Vec2 operator-() const { return {-x, -y}; }
  constexpr Vec2& operator+=(Vec2 o) {
    x += o.x;
    y += o.y;
    return *this;
  }
  constexpr Vec2& operator-=(Vec2 o) {
    x -= o.x;
    y -= o.y;
    return *this;
  }
  constexpr Vec2& operator*=(double s) {
    x *= s;
    y *= s;
    return *this;
  }
  constexpr bool operator==(const Vec2&) const = default;
};

constexpr double dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
constexpr double len2(Vec2 a) { return a.x * a.x + a.y * a.y; }
inline double len(Vec2 a) { return dm::sqrt(len2(a)); }
inline double dist(Vec2 a, Vec2 b) { return len(a - b); }
inline Vec2 norm(Vec2 a) {
  const double l = len(a);
  return l > 1e-9 ? a / l : Vec2{0.0, 0.0};
}
/// Scale `a` down so its length is at most `maxLen`.
inline Vec2 clampLen(Vec2 a, double maxLen) {
  const double l = len(a);
  return l > maxLen && l > 1e-12 ? a * (maxLen / l) : a;
}

struct Vec3 {
  double x = 0.0;
  double y = 0.0;
  double z = 0.0;

  constexpr Vec2 xy() const { return {x, y}; }
  constexpr Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
  constexpr Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
  constexpr Vec3& operator+=(Vec3 o) {
    x += o.x;
    y += o.y;
    z += o.z;
    return *this;
  }
  constexpr bool operator==(const Vec3&) const = default;
};

inline double len(Vec3 a) { return dm::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }

}   // namespace masim
