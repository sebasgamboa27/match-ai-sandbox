#include "ai/utility_brain.h"

#include <algorithm>
#include <vector>

#include "ai/curves.h"
#include "ai/evaluate.h"
#include "ai/fsm.h"
#include "ai/keeper_bt.h"
#include "ai/view.h"
#include "sim/formation.h"

namespace masim {

namespace {

constexpr double kStick = 0.08;   // hysteresis: bonus for keeping the current state
constexpr const char* kPassTo[kPerTeam] = {"pass to #1", "pass to #2", "pass to #3", "pass to #4",  "pass to #5", "pass to #6",
                                           "pass to #7", "pass to #8", "pass to #9", "pass to #10", "pass to #11"};

std::uint8_t u8(St s) { return static_cast<std::uint8_t>(s); }
St stOf(const Player& p) { return static_cast<St>(p.state); }
std::size_t ix(int i) { return static_cast<std::size_t>(i); }

Intent holdShape(const View& v, const Player& p, bool inPossession) {
  Intent in;
  in.target = shapeSlot(v.team, p.slot, v.ball(), inPossession);
  in.speed = 0.75;
  in.state = u8(St::HoldShape);
  return in;
}

// ------------------------------------------------------------------ on the ball

Intent onBall(const View& v, const Player& p, Pcg32& noise, PlayerDebug& dbg) {
  struct Opt {
    const char* label;
    double u;
    int kind;   // 0 pass, 1 shoot, 2 dribble, 3 hold, 4 clear
    PassEval pass;
  };
  std::vector<Opt> opts;
  opts.reserve(16);

  for (int j = 1; j < kPerTeam; ++j) {
    const Player& m = v.mine(j);
    if (m.id == p.id) continue;
    const double d = dist(m.pos, p.pos);
    if (d < 5.0 || d > 50.0) continue;
    const PassEval e = evaluatePass(v, p, m);
    opts.push_back({kPassTo[ix(j)], e.utility, 0, e});
  }
  const ShotEval shot = evaluateShot(v, p);
  opts.push_back({"shoot", shot.utility, 1, {}});
  const double pressure = v.nearestOpponentDist(p.pos);
  const double ahead = spaceAhead(v, p);
  const double toGo = kPitchLength - v.progress(p.pos);
  opts.push_back({"dribble", 0.6 * curve::rise(ahead, 2.5, 10.0) * (0.5 + 0.5 * curve::rise(toGo, 12.0, 50.0)), 2, {}});
  opts.push_back({"hold", 0.18 + 0.12 * curve::rise(pressure, 1.5, 6.0), 3, {}});
  opts.push_back({"clear", 0.9 * curve::close(v.progress(p.pos), 16.0, 30.0) * curve::close(pressure, 1.5, 4.0), 4, {}});
  for (Opt& o : opts) o.u += 0.02 * noise.uniform();   // break ties, add a little variety

  std::stable_sort(opts.begin(), opts.end(), [](const Opt& a, const Opt& b) { return a.u > b.u; });
  for (const Opt& o : opts) dbg.add(o.label, o.u);   // best first; the viewer shows the top 8

  const Opt& best = opts.front();
  Intent in;
  in.state = u8(St::OnBall);
  in.speed = 0.85;
  in.target = p.pos;
  const Vec2 fwd = norm(v.attackGoal() - p.pos);
  const Player& opp = v.nearestOpponent(p.pos);
  const Vec2 away = norm(p.pos - opp.pos) * curve::close(pressure, 2.0, 8.0);
  switch (best.kind) {
    case 0:
      in.action = Action::Pass;
      in.passTo = best.pass.to;
      in.kickTarget = best.pass.target;
      in.kickSpeed = best.pass.speed;
      in.kickLift = best.pass.lift;
      break;
    case 1:
      in.action = Action::Shoot;
      in.kickTarget = shot.aim;
      in.kickSpeed = 27.0;
      in.kickLift = 1.2;
      break;
    case 2:
      in.action = Action::Dribble;
      in.target = p.pos + norm(fwd + away * 0.6) * 8.0;
      break;
    case 3:
      in.action = Action::Dribble;
      in.target = p.pos + norm(away + fwd * 0.2) * 4.0;
      in.speed = 0.45;
      break;
    default:
      in.action = Action::Clear;
      in.kickTarget = toTeam(v.team, {70.0, v.team == 0 ? p.pos.y : kPitchWidth - p.pos.y});
      in.kickSpeed = 23.0;
      in.kickLift = 9.0;
      break;
  }
  in.target.x = dm::clamp(in.target.x, 1.0, kPitchLength - 1.0);
  in.target.y = dm::clamp(in.target.y, 1.0, kPitchWidth - 1.0);
  dbg.state = "on ball";
  return in;
}

// ------------------------------------------------------------------ attacking, off the ball

Intent attack(const View& v, const Player& p, Vec2 carrier, PlayerDebug& dbg) {
  const Vec2 slot = shapeSlot(v.team, p.slot, v.ball(), true);
  const bool was = [&] {
    const St s = stOf(p);
    return s == St::Support || s == St::Run;
  }();
  // support: the best nearby spot that is open, has a clear lane from the ball and gains ground
  const double support = 0.55 * curve::close(dist(slot, carrier), 10.0, 32.0) * (p.role == Role::DEF ? 0.4 : 1.0);
  // run in behind: forwards, held level with the last defender (a soft offside line)
  double lastLine = 0.0;
  for (int k = 1; k < kPerTeam; ++k) lastLine = dm::max(lastLine, v.progress(v.theirsAt(k).pos));
  const double run = p.role == Role::FWD ? 0.5 * curve::rise(v.progress(carrier), 35.0, 70.0) : 0.0;
  const double hold = 0.3;
  const double uSupport = support + (stOf(p) == St::Support ? kStick : 0.0);
  const double uRun = run + (stOf(p) == St::Run ? kStick : 0.0);
  const double uHold = hold + (!was ? kStick : 0.0);
  dbg.add("support", uSupport);
  dbg.add("run in behind", uRun);
  dbg.add("hold shape", uHold);

  Intent in;
  if (uRun >= uSupport && uRun >= uHold) {
    in.state = u8(St::Run);
    const double depth = dm::min(lastLine + 0.5, kPitchLength - 6.0);
    in.target = toTeam(v.team, {depth, v.team == 0 ? slot.y : kPitchWidth - slot.y});
    in.speed = 0.95;
  } else if (uSupport >= uHold) {
    in.state = u8(St::Support);
    constexpr Vec2 kOffsets[] = {{0, 0}, {6, 0}, {-6, 0}, {0, 6}, {0, -6}, {4, 4}, {4, -4}, {-4, 4}, {-4, -4}};
    double best = -1.0;
    for (const Vec2 o : kOffsets) {
      Vec2 q = slot + o;
      q.x = dm::clamp(q.x, 2.0, kPitchLength - 2.0);
      q.y = dm::clamp(q.y, 2.0, kPitchWidth - 2.0);
      double lane = 1e9;
      for (int k = 0; k < kPerTeam; ++k) lane = dm::min(lane, segDist(v.theirsAt(k).pos, carrier, q));
      const double score = 0.45 * curve::rise(v.nearestOpponentDist(q), 2.0, 10.0) + 0.35 * curve::rise(lane, 0.5, 4.0) +
                           0.2 * curve::rise(v.progress(q) - v.progress(carrier), -10.0, 15.0);
      if (score > best) {
        best = score;
        in.target = q;
      }
    }
    in.speed = 0.85;
  } else {
    in = holdShape(v, p, true);
  }
  dbg.state = stateName(static_cast<St>(in.state));
  return in;
}

// ------------------------------------------------------------------ defending, off the ball

struct Cand {
  int slot;
  St st;
  int ref;   // opponent id for Mark
  double u;
};

void defend(const View& v, Vec2 threat, int carrierId, int skip, std::array<Intent, kPerTeam>& out, TeamDebug& dbg) {
  std::vector<Cand> cands;
  cands.reserve(160);
  const Vec2 goal = v.ownGoal();
  for (int i = 1; i < kPerTeam; ++i) {
    const Player& p = v.mine(i);
    if (p.id == skip) continue;
    const auto stick = [&](St s, int ref) { return stOf(p) == s && (s != St::Mark || p.ref == ref) ? kStick : 0.0; };
    const double dThreat = dist(p.pos, threat);
    const double press = curve::close(dThreat, 3.0, 25.0);
    const double goalSide = curve::rise(v.progress(threat) - v.progress(p.pos), -3.0, 8.0);
    const double cover = 0.8 * curve::bump(dThreat, 5.0, 13.0, 26.0) * goalSide;
    cands.push_back({i, St::Press, -1, press + stick(St::Press, -1)});
    cands.push_back({i, St::Cover, -1, cover + stick(St::Cover, -1)});
    double bestMark = 0.0;
    for (int k = 1; k < kPerTeam; ++k) {
      const Player& o = v.theirsAt(k);
      if (o.id == carrierId) continue;
      const double danger = curve::close(v.progress(o.pos), 15.0, 60.0);   // closer to our goal = more dangerous
      const double mark = 0.85 * curve::close(dist(p.pos, o.pos), 3.0, 18.0) * (0.35 + 0.65 * danger);
      cands.push_back({i, St::Mark, o.id, mark + stick(St::Mark, o.id)});
      bestMark = dm::max(bestMark, mark);
    }
    cands.push_back({i, St::HoldShape, -1, 0.33 + stick(St::HoldShape, -1)});
    PlayerDebug& d = dbg.players[ix(i)];
    d.add("press", press);
    d.add("cover", cover);
    d.add("mark", bestMark);
    d.add("hold shape", 0.33);
  }
  // greedy assignment: best scores first; one presser, one cover, one marker per opponent
  std::stable_sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) {
    if (a.u != b.u) return a.u > b.u;
    if (a.slot != b.slot) return a.slot < b.slot;
    return static_cast<int>(a.st) < static_cast<int>(b.st);
  });
  std::array<bool, kPerTeam> done{};
  std::array<bool, kPlayers> marked{};
  int pressers = 0, covers = 0;
  for (const Cand& c : cands) {
    if (done[ix(c.slot)]) continue;
    if (c.st == St::Press && pressers >= 1) continue;
    if (c.st == St::Cover && covers >= 1) continue;
    if (c.st == St::Mark && marked[ix(c.ref)]) continue;
    const Player& p = v.mine(c.slot);
    Intent in;
    in.state = u8(c.st);
    switch (c.st) {
      case St::Press:
        in.target = threat + norm(goal - threat) * 1.2;
        in.speed = 1.0;
        ++pressers;
        break;
      case St::Cover: {
        const Vec2 spot = threat + norm(goal - threat) * 10.0;
        const Vec2 slot = shapeSlot(v.team, c.slot, v.ball(), false);
        in.target = slot + (spot - slot) * 0.6;
        in.speed = 0.9;
        ++covers;
        break;
      }
      case St::Mark: {
        const Player& o = v.s.players[ix(c.ref)];
        in.target = o.pos + norm(goal - o.pos) * 2.0;
        in.ref = c.ref;
        in.speed = 0.95;
        marked[ix(c.ref)] = true;
        break;
      }
      default: in = holdShape(v, p, false); break;
    }
    out[ix(c.slot)] = in;
    dbg.players[ix(c.slot)].state = stateName(c.st);
    done[ix(c.slot)] = true;
  }
}

}   // namespace

void UtilityBrain::decide(const MatchState& s, int team, std::array<Intent, kPerTeam>& out, TeamDebug& dbg) const {
  const View v(s, team);
  Pcg32 noise(mixSeed(s.seed, static_cast<std::uint64_t>(s.tick), static_cast<std::uint64_t>(team)));
  const bool ourPass = v.loose && s.pass.team == team && s.pass.to >= 0;
  const bool theirPass = v.loose && s.pass.team == 1 - team && s.pass.to >= 0;
  const int first = v.loose ? v.firstToBall() : -1;

  // 1. keeper: behaviour tree
  out[0] = keeperBehaviour(v, v.mine(0), first, dbg.keeper, dbg.players[0]);

  // 2. outfield: utility chooses a state
  int chaser = -1;
  if (ourPass)
    chaser = s.pass.to;   // the receiver meets the ball…
  else if (v.loose && first != v.mine(0).id)
    chaser = first;   // …otherwise whoever gets there first

  if (v.ours) {
    for (int i = 1; i < kPerTeam; ++i) {
      const Player& p = v.mine(i);
      out[ix(i)] = p.id == v.owner ? onBall(v, p, noise, dbg.players[ix(i)]) : attack(v, p, v.ball(), dbg.players[ix(i)]);
    }
  } else if (v.theirs || theirPass) {
    const Vec2 threat = v.theirs ? v.ball() : s.players[ix(s.pass.to)].pos;   // their carrier, or their receiver
    defend(v, threat, v.theirs ? v.owner : s.pass.to, chaser, out, dbg);
  } else {
    const bool lastOurs = s.possessionTeam == team;
    for (int i = 1; i < kPerTeam; ++i) {
      const Player& p = v.mine(i);
      out[ix(i)] = lastOurs ? attack(v, p, v.ball(), dbg.players[ix(i)]) : holdShape(v, p, false);
      if (!lastOurs) dbg.players[ix(i)].state = "hold shape";
    }
  }
  if (chaser >= 0 && s.players[ix(chaser)].team == team && chaser != v.mine(0).id) {
    const Player& p = s.players[ix(chaser)];
    Intent in;
    in.state = u8(ourPass ? St::Receive : St::Chase);
    in.target = v.intercept(p).point;
    in.chase = true;
    in.speed = 1.0;
    out[ix(p.slot)] = in;
    dbg.players[ix(p.slot)].state = stateName(static_cast<St>(in.state));
  }

  // 3. the state machine has the last word: an illegal transition falls back to holding shape
  for (int i = 1; i < kPerTeam; ++i) {
    const Player& p = v.mine(i);
    const St from = stOf(p), to = static_cast<St>(out[ix(i)].state);
    if (!canTransition(from, to)) {
      out[ix(i)] = holdShape(v, p, v.ours);
      dbg.players[ix(i)].state = "hold shape (blocked)";
    }
  }
}

}   // namespace masim
