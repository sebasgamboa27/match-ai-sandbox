#pragma once
#include "ai/brain.h"

namespace masim {

/// The deliberately flat decision code: one function, if/else all the way down.
class FlatBrain final : public Brain {
 public:
  std::string_view name() const override { return "flat"; }
  void decide(const MatchState& s, int team, std::array<Intent, kPerTeam>& out, TeamDebug& dbg) const override;
};

}   // namespace masim
