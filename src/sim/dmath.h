#pragma once
// Deterministic maths for the simulation.
//
// IEEE-754 guarantees correctly rounded + - * / and sqrt, so those give the same bits on every
// compiler and CPU (as long as FMA contraction and fast-math are off, see CMakeLists.txt).
// sin/cos/exp/pow/atan2 from <cmath> come from each platform's libm and are NOT guaranteed to
// match across MSVC, glibc and Apple's libm. The sim uses the polynomial versions below,
// built only from + - * /.
#include <cmath>

namespace masim::dm {

inline constexpr double kPi = 3.141592653589793;
inline constexpr double kTau = 6.283185307179586;

inline double sqrt(double x) { return std::sqrt(x); }  // correctly rounded by IEEE-754
inline constexpr double abs(double x) { return x < 0.0 ? -x : x; }
inline constexpr double min(double a, double b) { return b < a ? b : a; }
inline constexpr double max(double a, double b) { return a < b ? b : a; }
inline constexpr double clamp(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline constexpr double lerp(double a, double b, double t) { return a + (b - a) * t; }

/// Round half away from zero, without relying on the current rounding mode.
double round(double x);
/// sin via range reduction to [-pi/2, pi/2] and a degree-15 Taylor polynomial (|error| < 1e-9).
double sin(double x);
double cos(double x);
/// e^x via x = k*ln2 + r, Taylor series for e^r, exact scaling by 2^k.
double exp(double x);

}  // namespace masim::dm
