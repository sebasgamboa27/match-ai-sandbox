#pragma once
// FNV-1a (64-bit) over the exact bit patterns of the sim state. Bytes are fed in a fixed
// (little-endian) order with shifts, so the hash doesn't depend on the host's byte order.
#include <bit>
#include <cstdint>

namespace masim {

class Hasher {
 public:
  constexpr Hasher& u64(std::uint64_t v) {
    for (unsigned i = 0; i < 8u; ++i) {
      h_ ^= (v >> (8u * i)) & 0xffu;
      h_ *= 0x100000001b3ULL;
    }
    return *this;
  }
  constexpr Hasher& i64(std::int64_t v) { return u64(static_cast<std::uint64_t>(v)); }
  constexpr Hasher& f64(double v) { return u64(std::bit_cast<std::uint64_t>(v)); }
  constexpr std::uint64_t value() const { return h_; }

 private:
  std::uint64_t h_ = 0xcbf29ce484222325ULL;
};

}   // namespace masim
