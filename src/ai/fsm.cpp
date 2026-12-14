#include "ai/fsm.h"

#include <array>

namespace masim {

namespace {
constexpr std::size_t N = static_cast<std::size_t>(St::Count);
constexpr unsigned bit(St s) { return 1u << static_cast<unsigned>(s); }
constexpr unsigned kAll = (1u << N) - 1u;

// Row = from, bits = allowed `to`. Outfield states can't become Keeper and vice versa.
constexpr std::array<unsigned, N> kAllowed = [] {
  std::array<unsigned, N> t{};
  for (unsigned& row : t) row = kAll & ~bit(St::Keeper);
  t[static_cast<std::size_t>(St::Keeper)] = bit(St::Keeper) | bit(St::OnBall) | bit(St::Chase);
  t[static_cast<std::size_t>(St::OnBall)] |= bit(St::Keeper);
  t[static_cast<std::size_t>(St::Chase)] |= bit(St::Keeper);
  return t;
}();
}   // namespace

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

}   // namespace masim
