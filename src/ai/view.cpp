#include "ai/view.h"

#include <limits>

#include "sim/formation.h"

namespace masim {

View::View(const MatchState& state, int t)
    : s(state),
      team(t),
      owner(state.ball.owner),
      ours(owner >= 0 && state.players[static_cast<std::size_t>(owner)].team == t),
      theirs(owner >= 0 && state.players[static_cast<std::size_t>(owner)].team != t),
      loose(owner < 0) {
  if (loose) {
    predictBall(s.ball, static_cast<int>(pred.size()), pred.data());
  } else {
    pred.fill(s.ball.pos);
  }
}

bool View::inOwnBox(Vec2 p) const {
  const Vec2 q = toTeam(team, p);
  return q.x <= kBoxDepth && dm::abs(q.y - 34.0) <= kBoxHalfWidth;
}

Intercept View::intercept(const Player& p) const { return interceptBall(p, pred.data(), static_cast<int>(pred.size())); }

int View::firstToBall() const {
  int best = -1, bestT = std::numeric_limits<int>::max();
  for (int i = 0; i < kPerTeam; ++i) {
    const Player& p = mine(i);
    if (p.role == Role::GK && !inOwnBox(ball())) continue;
    if (p.cooldown > 0) continue;
    const Intercept it = intercept(p);
    const int t = it.reachable ? it.ticks : it.ticks + static_cast<int>(dist(p.pos, it.point) / p.maxSpeed * kHz);
    if (t < bestT) {
      bestT = t;
      best = p.id;
    }
  }
  return best;
}

const Player& View::nearestOpponent(Vec2 p) const {
  int best = 0;
  double bd = 1e18;
  for (int i = 0; i < kPerTeam; ++i) {
    const double d = len2(theirsAt(i).pos - p);
    if (d < bd) {
      bd = d;
      best = i;
    }
  }
  return theirsAt(best);
}

double View::nearestOpponentDist(Vec2 p) const { return dist(nearestOpponent(p).pos, p); }

}   // namespace masim
