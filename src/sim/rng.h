#pragma once
// PCG32 (O'Neill, pcg-random.org): small, fast, and only integer arithmetic, so the sequence is
// identical on every platform for the same seed.
#include <cstdint>

namespace masim {

class Pcg32 {
 public:
  constexpr Pcg32() = default;
  constexpr explicit Pcg32(std::uint64_t seed, std::uint64_t stream = 54u) { reseed(seed, stream); }

  constexpr void reseed(std::uint64_t seed, std::uint64_t stream = 54u) {
    state_ = 0u;
    inc_ = (stream << 1u) | 1u;
    next();
    state_ += seed;
    next();
  }

  constexpr std::uint32_t next() {
    const std::uint64_t old = state_;
    state_ = old * 6364136223846793005ULL + inc_;
    const auto xorshifted = static_cast<std::uint32_t>(((old >> 18u) ^ old) >> 27u);
    const auto rot = static_cast<std::uint32_t>(old >> 59u);
    return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
  }

  /// Uniform double in [0, 1).
  constexpr double uniform() { return static_cast<double>(next()) * (1.0 / 4294967296.0); }
  constexpr double range(double a, double b) { return a + uniform() * (b - a); }
  /// Roughly normal (mean 0, sd 1): sum of 12 uniforms minus 6 (no log/sqrt/cos needed).
  constexpr double gauss() {
    double s = 0.0;
    for (int i = 0; i < 12; ++i) s += uniform();
    return s - 6.0;
  }

  constexpr std::uint64_t state() const { return state_; }
  constexpr bool operator==(const Pcg32&) const = default;

 private:
  std::uint64_t state_ = 0x853c49e6748fea9bULL;
  std::uint64_t inc_ = 0xda3e39cb94b95bdbULL;
};

/// Mix several integers into one seed (splitmix64 finaliser), e.g. for per-tick noise streams.
constexpr std::uint64_t mixSeed(std::uint64_t a, std::uint64_t b, std::uint64_t c = 0) {
  std::uint64_t z = a * 0x9E3779B97F4A7C15ULL ^ (b + 0x632BE59BD9B4E019ULL) ^ (c * 0x94D049BB133111EBULL);
  z = (z ^ (z >> 30u)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27u)) * 0x94D049BB133111EBULL;
  return z ^ (z >> 31u);
}

}   // namespace masim
