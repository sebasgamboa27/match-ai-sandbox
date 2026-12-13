#include "ai/fsm.h"

#include <array>

namespace masim {

namespace {
constexpr std::size_t N = static_cast<std::size_t>(St::Count);
constexpr std::uint16_t bit(St s) { return static_cast<std::uint16_t>(1u << static_cast<unsigned>(s)); }
constexpr std::uint16_t any() { return static_cast<std::uint16_t>((1u << N) - 1u); }

// Row = from, bits = allowed `to`. Outfield states can't become Keeper and vice versa.
constexpr std::array<std::uint16_t, N> kAllowed = [] {
  std::array<std::uint16_t, N> t{};
  const std::uint16_t outfield = static_cast<std::uint16_t>(any() & ~bit(St::Keeper));
  for (std::size_t i = 0; i < N; ++i) t[i] = outfield;
  t[static_cast<std::size_t>(St::Keeper)] = static_cast<std::uint16_t>(bit(St::Keeper) | bit(St::OnBall) | bit(St::Chase));
  t[static_cast<std::size_t>(St::OnBall)] |= bit(St::Keeper);
  t[static_cast<std::size_t>(St::Chase)] |= bit(St::Keeper);
  return t;
}();
}  // namespace

const char* stateName(St s) {
  switch (s) {
    case St::HoldShape: return "hold shape";
    case St::Support: return "support";
    case St::Run: return "run in behind";
    case St::Receive: return "receive";
    case St::Chase: return "chase";
    case St::Press: return "press";
    case St::Cover: return "cover";
    case St::Mark: return "mark";
    case St::OnBall: return "on ball";
    case St::Keeper: return "keeper";
    case St::Count: break;
  }
  return "?";
}

bool canTransition(St from, St to) {
  if (from == to) return true;
  return (kAllowed[static_cast<std::size_t>(from)] & bit(to)) != 0;
}

}  // namespace masim
