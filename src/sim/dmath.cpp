#include "sim/dmath.h"

namespace masim::dm {

namespace {
constexpr double kHalfPi = 1.5707963267948966;
constexpr double kLn2 = 0.6931471805599453;
}   // namespace

double round(double x) {
  // trunc via integer conversion is exact for the magnitudes the sim uses (|x| < 2^52)
  const double t = static_cast<double>(static_cast<long long>(x));
  const double frac = x - t;
  if (frac >= 0.5) return t + 1.0;
  if (frac <= -0.5) return t - 1.0;
  return t;
}

double sin(double x) {
  double r = x - round(x / kTau) * kTau;
  if (r > kHalfPi)
    r = kPi - r;
  else if (r < -kHalfPi)
    r = -kPi - r;
  const double r2 = r * r;
  return r * (1.0 + r2 * (-1.0 / 6.0 +
                          r2 * (1.0 / 120.0 +
                                r2 * (-1.0 / 5040.0 +
                                      r2 * (1.0 / 362880.0 + r2 * (-1.0 / 39916800.0 + r2 * (1.0 / 6227020800.0 +
                                                                                             r2 * (-1.0 / 1307674368000.0))))))));
}

double cos(double x) { return sin(x + kHalfPi); }

double exp(double x) {
  const double k = round(x / kLn2);
  const double r = x - k * kLn2;
  double term = 1.0, sum = 1.0;
  for (int i = 1; i <= 14; ++i) {
    term = term * r / static_cast<double>(i);
    sum += term;
  }
  const long long n = static_cast<long long>(k);
  if (n > 0)
    for (long long i = 0; i < n; ++i) sum *= 2.0;
  else
    for (long long i = 0; i < -n; ++i) sum *= 0.5;
  return sum;
}

}   // namespace masim::dm
