// State machine, response curves, evaluation, the keeper's behaviour tree and the utility brain.
#include <catch2/catch_test_macros.hpp>
#include <cstring>

#include "ai/curves.h"
#include "ai/evaluate.h"
#include "ai/flat_brain.h"
#include "ai/fsm.h"
#include "ai/keeper_bt.h"
#include "ai/utility_brain.h"

using namespace masim;

namespace {
const UtilityBrain kUtility;
const FlatBrain kFlat;

/// A match moved into open play, so tests can rearrange players and ball.
MatchState openPlay() {
  Match m(1, &kUtility, &kUtility);
  for (int i = 0; i < 90; ++i) m.step();
  MatchState s = m.state();
  s.phase = Phase::Play;
  return s;
}
Player& player(MatchState& s, int team, int slot) { return s.players[static_cast<std::size_t>(team * kPerTeam + slot)]; }
}   // namespace

TEST_CASE("state machine: outfield and keeper states don't mix") {
  REQUIRE(canTransition(St::HoldShape, St::Press));
  REQUIRE(canTransition(St::Press, St::Receive));
  REQUIRE(canTransition(St::Keeper, St::OnBall));
  REQUIRE_FALSE(canTransition(St::Press, St::Keeper));
  REQUIRE_FALSE(canTransition(St::Keeper, St::Press));
  REQUIRE_FALSE(canTransition(St::Keeper, St::HoldShape));
  for (int i = 0; i < static_cast<int>(St::Count); ++i) REQUIRE(std::strcmp(stateName(static_cast<St>(i)), "?") != 0);
}

TEST_CASE("response curves stay in 0..1 with the right shape") {
  for (double x = -10.0; x <= 60.0; x += 0.25) {
    for (const double v : {curve::rise(x, 0, 30), curve::close(x, 4, 24), curve::bump(x, 5, 14, 26)}) {
      REQUIRE(v >= 0.0);
      REQUIRE(v <= 1.0);
    }
  }
  REQUIRE(curve::close(2.0, 4.0, 24.0) == 1.0);
  REQUIRE(curve::close(30.0, 4.0, 24.0) == 0.0);
  REQUIRE(curve::bump(14.0, 5.0, 14.0, 26.0) == 1.0);
  REQUIRE(curve::close(8.0, 4.0, 24.0) > curve::close(16.0, 4.0, 24.0));
}

TEST_CASE("a pass through an opponent is less safe than an open one") {
  MatchState s = openPlay();
  for (Player& p : s.players) p.pos = {p.team == 0 ? 5.0 : 100.0, 5.0 + p.slot * 5.0};   // everyone out of the way
  Player& from = player(s, 0, 6);
  Player& open = player(s, 0, 9);
  Player& blocked = player(s, 0, 10);
  from.pos = {40.0, 34.0};
  open.pos = {60.0, 20.0};
  blocked.pos = {60.0, 48.0};
  player(s, 1, 5).pos = {50.0, 41.0};   // standing in the lane to `blocked`
  s.ball.owner = from.id;
  const View v(s, 0);
  const PassEval a = evaluatePass(v, from, open), b = evaluatePass(v, from, blocked);
  REQUIRE(a.safety > b.safety);
  REQUIRE(a.utility > b.utility);
}

TEST_CASE("a central shot from 12 m beats a wide one from 30 m") {
  MatchState s = openPlay();
  Player& p = player(s, 0, 9);
  for (Player& q : s.players)
    if (q.team == 1 && q.slot != 0) q.pos = {60.0, 2.0 + q.slot};
  const View v(s, 0);
  p.pos = {93.0, 34.0};
  const double close = evaluateShot(v, p).utility;
  p.pos = {80.0, 8.0};
  const double far = evaluateShot(v, p).utility;
  REQUIRE(close > 0.5);
  REQUIRE(close > far * 3.0);
}

TEST_CASE("keeper behaviour tree: a shot on target sends him to the save point on his line") {
  MatchState s = openPlay();
  Player& gk = player(s, 0, 0);
  gk.pos = {4.0, 34.0};
  s.ball.owner = -1;
  s.ball.pos = {20.0, 30.0, 0.5};
  s.ball.vel = {-25.0, 1.5, 1.0};   // heading inside the near post
  const View v(s, 0);
  BtTrace trace;
  PlayerDebug dbg;
  const Intent in = keeperBehaviour(v, gk, -1, trace, dbg);
  bool saveNode = false;
  for (int i = 0; i < trace.n; ++i) {
    const BtNode& n = trace.nodes[static_cast<std::size_t>(i)];
    if (std::strcmp(n.name, "move to save point") == 0 && n.status == 'S') saveNode = true;
  }
  REQUIRE(saveNode);
  REQUIRE(in.target.x < 1.0);
  REQUIRE(in.target.y > 34.0 - kGoalHalfWidth);
  REQUIRE(in.target.y < 34.0 + kGoalHalfWidth);
}

TEST_CASE("keeper behaviour tree: with the ball he distributes and stops there") {
  MatchState s = openPlay();
  Player& gk = player(s, 0, 0);
  s.ball.owner = gk.id;
  const View v(s, 0);
  BtTrace trace;
  PlayerDebug dbg;
  const Intent in = keeperBehaviour(v, gk, -1, trace, dbg);
  REQUIRE((in.action == Action::Pass || in.action == Action::Clear));
  REQUIRE(trace.nodes[1].status == 'S');                                                            // "has ball -> distribute"
  for (int i = 2; i < trace.n; ++i) REQUIRE(trace.nodes[static_cast<std::size_t>(i)].depth >= 2);   // nothing after it ran
}

TEST_CASE("utility brain: one presser, one cover, one marker per opponent, no blocked transitions") {
  for (std::uint64_t seed : {1u, 2u, 3u}) {
    Match m(seed, &kUtility, &kFlat);
    for (int t = 0; t < 60 * 90; ++t) {
      m.step();
      if (t % kDecideEvery != 1) continue;
      const TeamDebug& d = m.debug(0);
      int press = 0, cover = 0;
      std::array<int, kPlayers> marks{};
      for (int i = 1; i < kPerTeam; ++i) {
        const Player& p = m.state().players[static_cast<std::size_t>(i)];
        const St st = static_cast<St>(p.state);
        press += st == St::Press;
        cover += st == St::Cover;
        if (st == St::Mark) ++marks[static_cast<std::size_t>(p.ref)];
        REQUIRE(std::strcmp(d.players[static_cast<std::size_t>(i)].state, "hold shape (blocked)") != 0);
      }
      REQUIRE(press <= 1);
      REQUIRE(cover <= 1);
      for (int c : marks) REQUIRE(c <= 1);
    }
  }
}

TEST_CASE("the refactored brain beats the flat one") {
  int utility = 0, flat = 0;
  for (std::uint64_t seed = 1; seed <= 6; ++seed) {
    Match m(seed, &kUtility, &kFlat);
    for (int t = 0; t < 60 * 60 * 5; ++t) m.step();
    utility += m.state().stats.goals[0];
    flat += m.state().stats.goals[1];
  }
  REQUIRE(utility > flat);
}
