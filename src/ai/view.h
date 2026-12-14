#pragma once
// A team's view of the match, with the derived facts every brain needs (who has the ball,
// where it will be, who gets there first). Built once per decision.
#include <array>

#include "sim/match.h"
#include "sim/steering.h"

namespace masim {

struct View {
  View(const MatchState& state, int team);

  const MatchState& s;
  int team;
  int owner;                      // ball owner id or -1
  bool ours, theirs, loose;       // who has the ball
  std::array<Vec3, 180> pred{};   // ball path for the next 3 s if nobody touches it

  const Player& mine(int slot) const {
    return s.players[static_cast<std::size_t>(team) * kPerTeam + static_cast<std::size_t>(slot)];
  }
  const Player& theirsAt(int slot) const {
    return s.players[static_cast<std::size_t>(1 - team) * kPerTeam + static_cast<std::size_t>(slot)];
  }
  Vec2 ball() const { return s.ball.pos.xy(); }
  /// Centre of the goal we attack / defend.
  Vec2 attackGoal() const { return team == 0 ? Vec2{kPitchLength, 34.0} : Vec2{0.0, 34.0}; }
  Vec2 ownGoal() const { return team == 0 ? Vec2{0.0, 34.0} : Vec2{kPitchLength, 34.0}; }
  /// Distance up the pitch in our attacking direction (0 = our goal line, 105 = theirs).
  double progress(Vec2 p) const { return team == 0 ? p.x : kPitchLength - p.x; }
  bool inOwnBox(Vec2 p) const;
  Intercept intercept(const Player& p) const;
  /// Our player who reaches the loose ball first (keeper only if it's in our box).
  int firstToBall() const;
  /// The opponent nearest to `p`.
  const Player& nearestOpponent(Vec2 p) const;
  double nearestOpponentDist(Vec2 p) const;
};

}   // namespace masim
