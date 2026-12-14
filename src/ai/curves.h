#pragma once
// Response curves: map a raw measurement (metres, seconds) to a 0..1 score.
// Polynomials only, so they are deterministic like the rest of the sim.
#include "sim/dmath.h"

namespace masim::curve {

/// 0 at x <= x0, 1 at x >= x1, linear between (works with x0 > x1 for a falling ramp).
inline double rise(double x, double x0, double x1) { return dm::clamp((x - x0) / (x1 - x0), 0.0, 1.0); }
/// smoothstep: eases in and out of 0..1.
inline double smooth(double t) { return t * t * (3.0 - 2.0 * t); }
/// 1 when close (<= nearD), falling smoothly to 0 at farD.
inline double close(double d, double nearD, double farD) { return smooth(1.0 - rise(d, nearD, farD)); }
/// 0 at lo, 1 at peak, back to 0 at hi.
inline double bump(double x, double lo, double peak, double hi) {
  return x <= peak ? smooth(rise(x, lo, peak)) : smooth(1.0 - rise(x, peak, hi));
}

}   // namespace masim::curve
