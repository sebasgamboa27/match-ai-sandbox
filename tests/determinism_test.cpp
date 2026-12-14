// Determinism: the same seed and brains give a bit-identical match, on every compiler and OS.
#include <catch2/catch_test_macros.hpp>
#include <cstdint>

#include "ai/flat_brain.h"
#include "ai/utility_brain.h"
#include "sim/match.h"

using namespace masim;

namespace {
const UtilityBrain kUtility;
const FlatBrain kFlat;

std::uint64_t run(std::uint64_t seed, int ticks, const Brain* home = &kUtility, const Brain* away = &kUtility) {
  Match m(seed, home, away);
  for (int i = 0; i < ticks; ++i) {
    m.step();
    m.drainEvents();
  }
  return m.hash();
}
}  // namespace

TEST_CASE("two runs of the same seed stay identical tick by tick") {
  Match a(7, &kUtility, &kUtility), b(7, &kUtility, &kUtility);
  for (int i = 0; i < 3600; ++i) {
    a.step();
    b.step();
    if (i % 60 == 0) REQUIRE(a.state() == b.state());
  }
  REQUIRE(a.hash() == b.hash());
}

TEST_CASE("snapshot + restore + re-simulate equals running straight through") {
  // the viewer's replay scrubber relies on this
  Match straight(11, &kUtility, &kFlat);
  MatchState snap{};
  for (int i = 0; i < 2400; ++i) {
    if (i == 900) snap = straight.state();
    straight.step();
  }
  Match resumed(11, &kUtility, &kFlat);
  resumed.restore(snap);
  while (resumed.state().tick < 2400) resumed.step();
  REQUIRE(resumed.state() == straight.state());
}

TEST_CASE("different seeds give different matches") {
  REQUIRE(run(1, 1800) != run(2, 1800));
}

// Golden hashes after one minute of match time. Produced on macOS arm64 (Apple Clang); CI checks
// them with GCC and Clang on Linux x86-64, MSVC on Windows and Clang on macOS. If a deliberate
// sim change moves them, update them here; if they move on one platform only, something in the
// sim stopped being deterministic (see docs/determinism.md).
TEST_CASE("golden hashes") {
  CHECK(run(1, 3600) == 0xf2eb77d8450ad3f5ULL);
  CHECK(run(2, 3600) == 0xeadc7e4e4136dbd8ULL);
  CHECK(run(3, 3600) == 0x1b98de37582b01e4ULL);
  CHECK(run(4, 3600, &kUtility, &kFlat) == 0xce85f82d9dbe3861ULL);
}
