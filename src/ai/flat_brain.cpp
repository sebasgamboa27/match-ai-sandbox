#include "ai/flat_brain.h"

#include "ai/view.h"
#include "sim/formation.h"

namespace masim {

void FlatBrain::decide(const MatchState& s, int team, std::array<Intent, kPerTeam>& out, TeamDebug& dbg) const {
  const View v(s, team);
  const int chaser = v.ours ? -1 : v.firstToBall();
  for (int i = 0; i < kPerTeam; ++i) {
    const Player& p = v.mine(i);
    Intent in;
    in.target = shapeSlot(team, i, v.ball(), v.ours);
    in.speed = 0.75;
    dbg.players[static_cast<std::size_t>(i)].state = "shape";

    if (p.id == v.owner) {
      const Vec2 goal = v.attackGoal();
      if (dist(p.pos, goal) < 24.0) {
        in.action = Action::Shoot;
        in.kickTarget = goal;
        in.kickSpeed = 25.0;
        in.kickLift = 1.5;
        dbg.players[static_cast<std::size_t>(i)].state = "shoot";
      } else {
        int best = -1;
        double bestProg = v.progress(p.pos) + 2.0;
        for (int j = 0; j < kPerTeam; ++j) {
          const Player& m = v.mine(j);
          if (m.id == p.id || dist(m.pos, p.pos) > 35.0) continue;
          if (v.progress(m.pos) > bestProg) { bestProg = v.progress(m.pos); best = j; }
        }
        if (best >= 0) {
          const Player& m = v.mine(best);
          in.action = Action::Pass;
          in.passTo = m.id;
          in.kickTarget = m.pos;
          in.kickSpeed = groundPassSpeed(dist(p.pos, m.pos), 4.0);
          dbg.players[static_cast<std::size_t>(i)].state = "pass";
        } else {
          in.action = Action::Dribble;
          in.target = goal;
          in.speed = 0.85;
          dbg.players[static_cast<std::size_t>(i)].state = "dribble";
        }
      }
    } else if (p.id == chaser) {
      in.target = v.intercept(p).point;
      in.speed = 1.0;
      dbg.players[static_cast<std::size_t>(i)].state = "chase";
    }
    out[static_cast<std::size_t>(i)] = in;
  }
}

}  // namespace masim
