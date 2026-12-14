#include "ai/flat_brain.h"

#include "ai/view.h"
#include "sim/formation.h"

namespace masim {

namespace {
double segDist(Vec2 p, Vec2 a, Vec2 b) {
  const Vec2 ab = b - a;
  const double l2 = len2(ab);
  const double t = l2 > 0.0 ? dm::clamp(dot(p - a, ab) / l2, 0.0, 1.0) : 0.0;
  return dist(p, a + ab * t);
}
}   // namespace

// Deliberately flat: every rule for every player in one function, decided top to bottom.
// It works, but adding a behaviour means threading another branch through all of it, nothing
// can be tuned or inspected in isolation, and the priorities are implicit in the if/else order.
// See ai/utility_brain.cpp for the refactor.
void FlatBrain::decide(const MatchState& s, int team, std::array<Intent, kPerTeam>& out, TeamDebug& dbg) const {
  const View v(s, team);
  const int chaser = v.ours ? -1 : v.firstToBall();
  // our outfield player nearest to their ball carrier presses
  int presser = -1;
  if (v.theirs) {
    double bd = 1e9;
    for (int j = 1; j < kPerTeam; ++j) {
      const double d = dist(v.mine(j).pos, v.ball());
      if (d < bd && v.mine(j).id != chaser) {
        bd = d;
        presser = v.mine(j).id;
      }
    }
    if (bd > 25.0) presser = -1;
  }

  for (int i = 0; i < kPerTeam; ++i) {
    const Player& p = v.mine(i);
    PlayerDebug& pd = dbg.players[static_cast<std::size_t>(i)];
    Intent in;
    in.target = shapeSlot(team, i, v.ball(), v.ours);
    in.speed = 0.75;
    pd.state = "shape";

    if (p.role == Role::GK) {
      if (p.id == v.owner) {
        // distribute: nearest open defender, else kick it long
        int best = -1;
        double bd = 1e9;
        for (int j = 1; j < kPerTeam; ++j) {
          const Player& m = v.mine(j);
          if (v.nearestOpponentDist(m.pos) < 8.0) continue;
          const double d = dist(m.pos, p.pos);
          if (d < bd) {
            bd = d;
            best = j;
          }
        }
        if (best >= 0) {
          in.action = Action::Pass;
          in.passTo = v.mine(best).id;
          in.kickTarget = v.mine(best).pos;
          in.kickSpeed = groundPassSpeed(bd, 8.0);
          pd.state = "distribute";
        } else {
          in.action = Action::Clear;
          in.kickTarget = toTeam(team, {60.0, 34.0});
          in.kickSpeed = 24.0;
          in.kickLift = 9.0;
          pd.state = "clear";
        }
      } else if (v.loose && v.inOwnBox(v.ball()) && chaser == p.id) {
        in.target = v.intercept(p).point;
        in.speed = 1.0;
        in.chase = true;
        pd.state = "rush";
      } else {
        const Vec2 goal = v.ownGoal();
        const Vec2 dir = norm(v.ball() - goal);
        const double out_ = dm::clamp(dist(v.ball(), goal) * 0.12, 1.0, 6.0);
        in.target = goal + dir * out_;
        in.speed = 1.0;
        pd.state = "position";
      }
    } else if (p.id == v.owner) {
      const Vec2 goal = v.attackGoal();
      const double goalD = dist(p.pos, goal);
      const double pressure = v.nearestOpponentDist(p.pos);
      if (goalD < 25.0) {
        // shoot at the post away from the keeper
        const Player& keeper = v.theirsAt(0);
        const double side = keeper.pos.y < 34.0 ? 1.0 : -1.0;
        in.action = Action::Shoot;
        in.kickTarget = {goal.x, 34.0 + side * 2.6};
        in.kickSpeed = 26.0;
        in.kickLift = 1.0;
        pd.state = "shoot";
      } else if (v.inOwnBox(p.pos) && pressure < 4.0) {
        in.action = Action::Clear;
        in.kickTarget = toTeam(team, {65.0, p.pos.y});
        in.kickSpeed = 22.0;
        in.kickLift = 8.0;
        pd.state = "clear";
      } else {
        int best = -1;
        double bestScore = -1e9;
        bool bestClear = false;
        for (int j = 0; j < kPerTeam; ++j) {
          const Player& m = v.mine(j);
          if (m.id == p.id || m.role == Role::GK) continue;
          const double d = dist(m.pos, p.pos);
          if (d < 6.0 || d > 40.0) continue;
          double lane = 1e9;
          for (int k = 0; k < kPerTeam; ++k) lane = dm::min(lane, segDist(v.theirsAt(k).pos, p.pos, m.pos));
          const bool clear = lane > 2.5;
          double score = v.progress(m.pos) - v.progress(p.pos);
          if (clear)
            score += 10.0;
          else
            score -= 20.0;
          if (d > 30.0) score -= 5.0;
          if (score > bestScore) {
            bestScore = score;
            best = j;
            bestClear = clear;
          }
        }
        if (best >= 0 && bestScore > 5.0) {
          const Player& m = v.mine(best);
          const double d = dist(m.pos, p.pos);
          in.action = Action::Pass;
          in.passTo = m.id;
          in.kickTarget = m.pos + m.vel * 0.6;
          if (bestClear) {
            in.kickSpeed = groundPassSpeed(d, 8.0);
            pd.state = "pass";
          } else {
            in.kickSpeed = d / 1.6;
            in.kickLift = 7.0;
            pd.state = "lofted pass";
          }
        } else if (pressure > 4.0) {
          in.action = Action::Dribble;
          in.target = p.pos + norm(goal - p.pos) * 8.0;
          in.speed = 0.85;
          pd.state = "dribble";
        } else if (best >= 0) {
          const Player& m = v.mine(best);
          in.action = Action::Pass;
          in.passTo = m.id;
          in.kickTarget = m.pos;
          in.kickSpeed = groundPassSpeed(dist(m.pos, p.pos), 8.0);
          pd.state = "forced pass";
        } else {
          const Player& o = v.nearestOpponent(p.pos);
          in.action = Action::Dribble;
          in.target = p.pos + norm(p.pos - o.pos) * 5.0;
          in.speed = 0.7;
          pd.state = "shield";
        }
      }
    } else if (p.id == chaser) {
      in.target = v.intercept(p).point;
      in.speed = 1.0;
      in.chase = true;
      pd.state = "chase";
    } else if (p.id == presser) {
      in.target = v.ball() + norm(v.ownGoal() - v.ball()) * 1.5;
      in.speed = 1.0;
      pd.state = "press";
    } else if (v.theirs && p.role == Role::DEF) {
      // mark the nearest opponent in our half, goal-side
      int best = -1;
      double bd = 12.0;
      for (int k = 1; k < kPerTeam; ++k) {
        const Player& o = v.theirsAt(k);
        if (v.progress(o.pos) > 52.5) continue;
        const double d = dist(o.pos, in.target);
        if (d < bd) {
          bd = d;
          best = k;
        }
      }
      if (best >= 0) {
        const Player& o = v.theirsAt(best);
        in.target = o.pos + norm(v.ownGoal() - o.pos) * 2.0;
        in.speed = 0.95;
        pd.state = "mark";
      }
    } else if (v.ours && s.pass.to == p.id) {
      in.target = v.intercept(p).point;
      in.speed = 1.0;
      pd.state = "receive";
    } else if (v.ours && p.role == Role::FWD) {
      in.target = in.target + norm(v.attackGoal() - in.target) * 10.0;
      in.speed = 0.9;
      pd.state = "run";
    }
    out[static_cast<std::size_t>(i)] = in;
  }
}

}   // namespace masim
