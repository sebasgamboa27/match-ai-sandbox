#pragma once
// Per-player states for the utility brain. The utility layer chooses a state; the state decides
// how the player moves. Transitions are explicit so an illegal jump is caught, not hidden.
#include <cstdint>

namespace masim {

enum class St : std::uint8_t {
  HoldShape,   // stand in the team-shape slot
  Support,     // find space near the ball carrier and offer a passing lane
  Run,         // forward run in behind, held level with the last defender
  Receive,     // a pass is coming to me: meet the ball
  Chase,       // loose ball and I get there first
  Press,       // close down their ball carrier, goal-side
  Cover,       // sit between the ball and our goal behind the presser
  Mark,        // stay goal-side of a dangerous opponent
  OnBall,      // I have the ball (the on-ball utility picks pass/shoot/dribble/hold/clear)
  Keeper,      // goalkeeper, run by the behaviour tree
  Count
};

const char* stateName(St s);

/// Is `from -> to` a legal transition?
bool canTransition(St from, St to);

}   // namespace masim
