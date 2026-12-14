#include "ai/keeper_bt.h"

#include "ai/evaluate.h"
#include "ai/fsm.h"
#include "sim/formation.h"

namespace masim {

namespace {

/// Runs `fn`, records the node and its result in the trace.
template <class F>
bool node(BtTrace& t, const char* name, int depth, F&& fn) {
  const int i = t.push(name, depth);
  const bool ok = fn();
  t.nodes[static_cast<std::size_t>(i)].status = ok ? 'S' : 'F';
  return ok;
}

}   // namespace

Intent keeperBehaviour(const View& v, const Player& gk, int firstToBall, BtTrace& t, PlayerDebug& dbg) {
  Intent in;
  in.state = static_cast<std::uint8_t>(St::Keeper);
  in.speed = 1.0;
  in.target = gk.pos;
  const Vec2 goal = v.ownGoal();

  node(t, "keeper", 0, [&] {
    return node(t, "has ball -> distribute", 1,
                [&] {
                  return node(t, "has ball?", 2, [&] { return v.owner == gk.id; }) && node(t, "distribute", 2, [&] {
                           PassEval best;
                           for (int j = 1; j < kPerTeam; ++j) {
                             const PassEval e = evaluatePass(v, gk, v.mine(j));
                             if (e.utility > best.utility) best = e;
                           }
                           if (best.to >= 0 && best.utility > 0.3) {
                             in.action = Action::Pass;
                             in.passTo = best.to;
                             in.kickTarget = best.target;
                             in.kickSpeed = best.speed;
                             in.kickLift = best.lift;
                             dbg.add("pass", best.utility);
                           } else {
                             // kick long towards the flank with fewer opponents
                             int left = 0;
                             for (int k = 0; k < kPerTeam; ++k) left += v.theirsAt(k).pos.y < 34.0 ? 1 : 0;
                             const double y = left > kPerTeam / 2 ? 54.0 : 14.0;
                             in.action = Action::Clear;
                             in.kickTarget = toTeam(v.team, {62.0, v.team == 0 ? y : kPitchWidth - y});
                             in.kickSpeed = 24.0;
                             in.kickLift = 9.0;
                             dbg.add("clear", 1.0);
                           }
                           in.state = static_cast<std::uint8_t>(St::OnBall);
                           return true;
                         });
                }) ||
           node(t, "shot -> save line", 1,
                [&] {
                  Vec2 cross{};
                  return node(t, "ball heading into goal?", 2,
                              [&] {
                                if (!v.loose) return false;
                                for (std::size_t i = 0; i < 90; ++i) {
                                  const Vec3& q = v.pred[i];
                                  if (v.progress(q.xy()) < 0.0) {
                                    cross = q.xy();
                                    return dm::abs(q.y - 34.0) < kGoalHalfWidth + 0.6 && q.z < kGoalHeight + 0.4;
                                  }
                                }
                                return false;
                              }) &&
                         node(t, "move to save point", 2, [&] {
                           const Vec2 line = toTeam(v.team, {0.6, 0.0});
                           in.target = {line.x, dm::clamp(cross.y, 34.0 - kGoalHalfWidth, 34.0 + kGoalHalfWidth)};
                           return true;
                         });
                }) ||
           node(t, "loose in box -> claim", 1,
                [&] {
                  return node(t, "loose ball in my box?", 2, [&] { return v.loose && v.inOwnBox(v.ball()); }) &&
                         node(t, "first to it?", 2, [&] { return firstToBall == gk.id; }) && node(t, "chase", 2, [&] {
                           in.target = v.intercept(gk).point;
                           in.chase = true;
                           in.state = static_cast<std::uint8_t>(St::Chase);
                           return true;
                         });
                }) ||
           node(t, "position", 1, [&] {
             const Vec2 dir = norm(v.ball() - goal);
             const double out = dm::clamp(dist(v.ball(), goal) * 0.12, 1.0, 6.0);
             in.target = goal + dir * out;
             in.target.y = dm::clamp(in.target.y, 34.0 - kGoalHalfWidth - 1.0, 34.0 + kGoalHalfWidth + 1.0);
             in.speed = 0.9;
             return true;
           });
  });
  dbg.state = stateName(static_cast<St>(in.state));
  return in;
}

}   // namespace masim
