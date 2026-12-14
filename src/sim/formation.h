#pragma once
#include <array>

#include "sim/config.h"
#include "sim/player.h"

namespace masim {

/// 4-4-2 base positions for a team attacking towards x = 105 (team 0). Team 1 is mirrored.
struct SlotDef {
  Vec2 base;
  Role role = Role::MID;
};
extern const std::array<SlotDef, kPerTeam> kFormation;

/// Turn a team-0 position into `team`'s frame (and back: the mirror is its own inverse).
Vec2 toTeam(int team, Vec2 p);

/// Team shape: base slot shifted with the ball. The block pushes up as the ball moves towards
/// the opponents' goal (forwards move less), slides towards the ball side, and squeezes
/// vertically when defending.
Vec2 shapeSlot(int team, int slot, Vec2 ball, bool inPossession);

}   // namespace masim
