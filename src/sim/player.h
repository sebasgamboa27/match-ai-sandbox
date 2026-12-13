#pragma once
#include <cstdint>

#include "sim/vec.h"

namespace masim {

enum class Role : std::uint8_t { GK, DEF, MID, FWD };

enum class Action : std::uint8_t {
  None,     // just move to the target
  Pass,     // kick to kickTarget (ground or lofted)
  Shoot,    // kick at goal
  Dribble,  // keep the ball and run to target
  Clear,    // big kick away from danger
};

/// What a brain wants a player to do until the next decision tick.
struct Intent {
  Vec2 target{};           // where to run
  double speed = 1.0;      // fraction of top speed
  Action action = Action::None;
  Vec2 kickTarget{};
  double kickSpeed = 0.0;  // horizontal speed for the kick, m/s
  double kickLift = 0.0;   // initial vertical speed, m/s
  int passTo = -1;         // intended receiver (stats + receiver behaviour)
  bool chase = false;      // re-aim at the ball's predicted intercept point every tick
  std::uint8_t state = 0;  // brain-defined state id (FSM), kept on the player between decisions
  int ref = -1;            // brain-defined reference (e.g. who I'm marking)

  constexpr bool operator==(const Intent&) const = default;
};

struct Player {
  int id = 0;
  int team = 0;            // 0 attacks towards x = 105, 1 towards x = 0
  int slot = 0;            // 0..10 within the team (0 = keeper)
  Role role = Role::MID;
  Vec2 pos{};
  Vec2 vel{};
  Vec2 facing{1.0, 0.0};
  double maxSpeed = 7.5;   // m/s
  double accel = 6.0;      // m/s^2
  int cooldown = 0;        // ticks until this player may touch the ball again
  std::uint8_t state = 0;  // FSM state (owned by the brain)
  int ref = -1;
  int stateSince = 0;      // tick the state was entered
  Intent intent{};

  constexpr bool operator==(const Player&) const = default;
};

}  // namespace masim
