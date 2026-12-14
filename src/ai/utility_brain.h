#pragma once
#include "ai/brain.h"

namespace masim {

/// The refactored brain: per-player state machine (ai/fsm.h) chosen by utility scores
/// (ai/curves.h, ai/evaluate.h), with a behaviour tree for the goalkeeper (ai/keeper_bt.h).
class UtilityBrain final : public Brain {
 public:
  std::string_view name() const override { return "utility"; }
  void decide(const MatchState& s, int team, std::array<Intent, kPerTeam>& out, TeamDebug& dbg) const override;
};

}   // namespace masim
