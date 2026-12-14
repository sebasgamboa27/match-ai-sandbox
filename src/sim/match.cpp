#include "sim/match.h"

#include "sim/formation.h"
#include "sim/hash.h"
#include "sim/steering.h"

namespace masim {

namespace {

constexpr int kFirstTouch = 10;   // ticks a receiver needs before passing/shooting again

Vec2 rotate(Vec2 v, double a) {
  const double c = dm::cos(a), s = dm::sin(a);
  return {v.x * c - v.y * s, v.x * s + v.y * c};
}

bool inOwnBox(int team, Vec2 at) {
  const Vec2 q = toTeam(team, at);
  return q.x <= kBoxDepth && dm::abs(q.y - 34.0) <= kBoxHalfWidth;
}

std::size_t idx(int i) { return static_cast<std::size_t>(i); }

}   // namespace

const char* eventName(EventType t) {
  switch (t) {
    case EventType::Kickoff: return "kickoff";
    case EventType::Pass: return "pass";
    case EventType::Received: return "received";
    case EventType::Intercepted: return "intercepted";
    case EventType::Shot: return "shot";
    case EventType::Goal: return "goal";
    case EventType::Tackle: return "tackle";
    case EventType::Out: return "out";
    case EventType::Save: return "save";
  }
  return "?";
}

Match::Match(std::uint64_t seed, const Brain* home, const Brain* away) : brains_{home, away} {
  s_.seed = seed;
  s_.rng.reseed(seed);
  setupPlayers();
  kickoff(0);
}

void Match::setupPlayers() {
  for (int t = 0; t < 2; ++t) {
    for (int i = 0; i < kPerTeam; ++i) {
      Player& p = s_.players[idx(t * kPerTeam + i)];
      p.id = t * kPerTeam + i;
      p.team = t;
      p.slot = i;
      p.role = kFormation[idx(i)].role;
      p.maxSpeed = p.role == Role::GK ? 6.6 : s_.rng.range(7.0, 8.2);
      p.accel = p.role == Role::GK ? 7.0 : s_.rng.range(5.5, 7.0);
      p.facing = t == 0 ? Vec2{1.0, 0.0} : Vec2{-1.0, 0.0};
    }
  }
}

void Match::kickoff(int team) {
  s_.phase = Phase::Kickoff;
  s_.phaseUntil = s_.tick + kKickoffPause;
  s_.kickoffTeam = team;
  s_.restartTeam = -1;
  s_.pass = {};
  for (Player& p : s_.players) {
    Vec2 base = kFormation[idx(p.slot)].base;
    if (p.role == Role::FWD) base.x = p.team == team ? 50.0 : 42.0;   // opponents outside the circle
    p.pos = toTeam(p.team, base);
    p.vel = {};
    p.facing = p.team == 0 ? Vec2{1.0, 0.0} : Vec2{-1.0, 0.0};
    p.cooldown = 0;
    p.intent = Intent{};
    p.intent.target = p.pos;
    p.state = 0;
    p.ref = -1;
    p.stateSince = s_.tick;
  }
  Player& k = s_.players[idx(team * kPerTeam + 9)];
  k.pos = {kPitchLength / 2.0 + (team == 0 ? -kDribbleOffset : kDribbleOffset), kPitchWidth / 2.0};
  s_.ball = Ball{};
  s_.ball.owner = k.id;
  s_.ball.lastTouch = k.id;
  s_.ball.lastTeam = team;
  s_.possessionTeam = team;
  s_.ownSince = s_.tick;
  s_.rethink = true;
  emit(EventType::Kickoff, k.id, team);
}

void Match::step() {
  if (s_.phase == Phase::Goal && s_.tick >= s_.phaseUntil) kickoff(s_.kickoffTeam);
  if (s_.phase == Phase::Kickoff && s_.tick >= s_.phaseUntil) {
    s_.phase = Phase::Play;
    s_.ownSince = s_.tick - kFirstTouch;   // the kicker may play it straight away
    s_.rethink = true;
  }
  if (s_.phase == Phase::Restart && s_.tick >= s_.phaseUntil) s_.phase = Phase::Play;   // nobody took it: open play

  if (s_.phase != Phase::Kickoff) {
    if (s_.rethink || s_.tick % kDecideEvery == 0) decide();
    if (s_.ball.owner >= 0 && s_.phase != Phase::Goal) act(s_.players[idx(s_.ball.owner)]);
    move();
    moveBall();
    if (s_.phase == Phase::Play) contest();
    if (s_.phase != Phase::Goal) control();
    if (s_.phase == Phase::Play || s_.phase == Phase::Restart) checkOut();
  }
  if (s_.phase == Phase::Play && s_.ball.owner >= 0) ++s_.stats.possession[idx(s_.possessionTeam)];
  ++s_.tick;
}

void Match::decide() {
  s_.rethink = false;
  std::array<std::array<Intent, kPerTeam>, 2> out{};
  for (int t = 0; t < 2; ++t) {
    for (int i = 0; i < kPerTeam; ++i) out[idx(t)][idx(i)] = s_.players[idx(t * kPerTeam + i)].intent;
    debug_[idx(t)] = TeamDebug{};
    if (brains_[idx(t)]) brains_[idx(t)]->decide(s_, t, out[idx(t)], debug_[idx(t)]);
  }
  // apply after both teams decided, so neither team sees the other's new intents
  for (Player& p : s_.players) {
    const Intent& in = out[idx(p.team)][idx(p.slot)];
    if (in.state != p.state || in.ref != p.ref) p.stateSince = s_.tick;
    p.state = in.state;
    p.ref = in.ref;
    p.intent = in;
  }
}

void Match::inspect() {
  for (int t = 0; t < 2; ++t) {
    std::array<Intent, kPerTeam> scratch{};
    for (int i = 0; i < kPerTeam; ++i) scratch[idx(i)] = s_.players[idx(t * kPerTeam + i)].intent;
    debug_[idx(t)] = TeamDebug{};
    if (brains_[idx(t)]) brains_[idx(t)]->decide(s_, t, scratch, debug_[idx(t)]);
  }
}

void Match::act(Player& p) {
  const Action a = p.intent.action;
  if (a != Action::Pass && a != Action::Shoot && a != Action::Clear) return;
  if (s_.tick - s_.ownSince < kFirstTouch) return;
  kick(p);
}

void Match::kick(Player& p) {
  Intent& in = p.intent;
  Ball& b = s_.ball;
  Vec2 dir = norm(in.kickTarget - p.pos);
  if (len2(dir) == 0.0) dir = p.facing;
  // execution error, from the sim's own RNG stream
  const double spread = in.action == Action::Shoot ? 0.045 : in.action == Action::Clear ? 0.08 : 0.025;
  dir = rotate(dir, s_.rng.gauss() * spread);
  const double speed = in.kickSpeed * (1.0 + s_.rng.gauss() * 0.03);
  b.vel = {dir.x * speed, dir.y * speed, in.kickLift};
  b.pos.z = in.kickLift > 0.0 ? 0.05 : 0.0;
  b.owner = -1;
  b.lastTouch = p.id;
  b.lastTeam = p.team;
  p.cooldown = kKickCooldown;
  s_.rethink = true;

  if (in.action == Action::Pass) {
    ++s_.stats.passes[idx(p.team)];
    s_.pass = {p.id, in.passTo, p.team};
    emit(EventType::Pass, p.id, in.passTo);
  } else if (in.action == Action::Shoot) {
    ++s_.stats.shots[idx(p.team)];
    s_.pass = {};
    // on target if the free flight crosses the goal line inside the frame
    std::array<Vec3, 240> pred{};
    predictBall(b, static_cast<int>(pred.size()), pred.data());
    for (const Vec3& q : pred) {
      if (q.x < 0.0 || q.x > kPitchLength) {
        if (dm::abs(q.y - 34.0) < kGoalHalfWidth && q.z < kGoalHeight) ++s_.stats.onTarget[idx(p.team)];
        break;
      }
    }
    emit(EventType::Shot, p.id, p.team);
  } else {
    s_.pass = {};
  }
  in.action = Action::None;
}

void Match::move() {
  std::array<Vec2, kPlayers> desired{};
  std::array<Vec2, kPlayers> push{};
  // pursuit with interception: chasers re-aim at where the ball will be, every tick
  std::array<Vec3, 180> pred{};
  const bool loose = s_.ball.owner < 0 && s_.phase != Phase::Goal;
  if (loose) predictBall(s_.ball, static_cast<int>(pred.size()), pred.data());
  for (const Player& p : s_.players) {
    if (loose && p.intent.chase) {
      const Intercept it = interceptBall(p, pred.data(), static_cast<int>(pred.size()));
      const Vec2 d = it.point - p.pos;
      const double l = len(d);
      desired[idx(p.id)] = l > 1e-6 ? d * (p.maxSpeed * dm::min(1.0, l / 0.8) / l) : Vec2{};
    } else {
      desired[idx(p.id)] = arriveVelocity(p, p.intent.target, p.intent.speed);
    }
    push[idx(p.id)] = separation(p, s_.players);
  }
  for (Player& p : s_.players) {
    integrate(p, desired[idx(p.id)], push[idx(p.id)]);
    if (p.cooldown > 0) --p.cooldown;
  }
}

void Match::moveBall() {
  Ball& b = s_.ball;
  if (s_.phase == Phase::Goal) {   // in the net: let it settle
    b.vel = b.vel * 0.85;
    b.pos.x += b.vel.x * kDt;
    b.pos.y += b.vel.y * kDt;
    b.pos.z = dm::max(0.0, b.pos.z + b.vel.z * kDt);
    return;
  }
  if (b.owner >= 0) {
    const Player& o = s_.players[idx(b.owner)];
    b.pos = {o.pos.x + o.facing.x * kDribbleOffset, o.pos.y + o.facing.y * kDribbleOffset, 0.0};
    b.vel = {o.vel.x, o.vel.y, 0.0};
  } else {
    stepBall(b);
  }
}

void Match::contest() {
  Ball& b = s_.ball;
  if (b.owner < 0) return;
  Player& carrier = s_.players[idx(b.owner)];
  for (Player& d : s_.players) {
    if (d.team == carrier.team || d.cooldown > 0) continue;
    const double l = dist(d.pos, b.pos.xy());
    if (l > kTackleRadius) continue;
    const double chance = kTackleChance * (1.0 - l / kTackleRadius) * (d.role == Role::GK ? 3.0 : 1.0);
    if (s_.rng.uniform() >= chance) continue;
    const Vec2 dir = rotate(carrier.facing, s_.rng.range(-1.2, 1.2));
    const double speed = s_.rng.range(3.0, 6.0);
    b.owner = -1;
    b.vel = {dir.x * speed, dir.y * speed, 0.0};
    b.lastTouch = d.id;
    b.lastTeam = d.team;
    carrier.cooldown = kTackledCooldown;
    d.cooldown = 6;
    ++s_.stats.tackles[idx(d.team)];
    s_.pass = {};
    s_.rethink = true;
    emit(EventType::Tackle, d.id, carrier.id);
    return;
  }
}

void Match::control() {
  Ball& b = s_.ball;
  if (b.owner >= 0) return;
  const double speed = len(b.vel);
  int best = -1;
  double bestD = 1e9;
  for (const Player& p : s_.players) {
    if (p.cooldown > 0) continue;
    if (s_.phase == Phase::Restart && p.team != s_.restartTeam) continue;
    const bool keeper = p.role == Role::GK && inOwnBox(p.team, b.pos.xy());
    const double r = keeper ? 1.5 : kControlRadius;
    const double hmax = keeper ? 2.5 : kControlHeight;
    if (b.pos.z > hmax || speed > (keeper ? 35.0 : kControlMaxSpeed)) continue;
    const double d = dist(p.pos, b.pos.xy());
    if (d <= r && d < bestD) {
      bestD = d;
      best = p.id;
    }
  }
  if (best < 0) return;
  Player& p = s_.players[idx(best)];
  if (s_.pass.from >= 0) {
    if (p.team == s_.pass.team) {
      if (p.id != s_.pass.from) {
        ++s_.stats.passesDone[idx(p.team)];
        emit(EventType::Received, p.id, s_.pass.from);
      }
    } else {
      emit(EventType::Intercepted, p.id, s_.pass.from);
    }
    s_.pass = {};
  }
  if (p.role == Role::GK && b.lastTeam != p.team && speed > 12.0) emit(EventType::Save, p.id, p.team);
  b.owner = p.id;
  b.lastTouch = p.id;
  b.lastTeam = p.team;
  b.vel = {};
  b.pos.z = 0.0;
  s_.possessionTeam = p.team;
  s_.ownSince = s_.tick;
  s_.rethink = true;
  p.intent.action = Action::None;
  if (s_.phase == Phase::Restart) s_.phase = Phase::Play;
}

void Match::checkOut() {
  Ball& b = s_.ball;
  const bool outX = b.pos.x < 0.0 || b.pos.x > kPitchLength;
  const bool outY = b.pos.y < 0.0 || b.pos.y > kPitchWidth;
  if (!outX && !outY) return;
  const Vec3 at = b.pos;
  b.owner = -1;
  s_.pass = {};
  s_.rethink = true;
  if (outX && dm::abs(at.y - 34.0) < kGoalHalfWidth && at.z < kGoalHeight) {
    const int scorer = at.x > kPitchLength ? 0 : 1;
    ++s_.stats.goals[idx(scorer)];
    emit(EventType::Goal, b.lastTouch, scorer);
    s_.phase = Phase::Goal;
    s_.phaseUntil = s_.tick + kGoalPause;
    s_.kickoffTeam = 1 - scorer;
    b.vel = b.vel * 0.3;
    return;
  }
  emit(EventType::Out, b.lastTouch, b.lastTeam);
  b.vel = {};
  if (outX) {
    const int defending = at.x < 0.0 ? 0 : 1;
    if (b.lastTeam == defending) {   // corner
      s_.restartTeam = 1 - defending;
      b.pos = {at.x < 0.0 ? 0.5 : kPitchLength - 0.5, at.y < 34.0 ? 0.5 : kPitchWidth - 0.5, 0.0};
    } else {   // goal kick
      s_.restartTeam = defending;
      b.pos = {at.x < 0.0 ? 5.5 : kPitchLength - 5.5, 34.0, 0.0};
    }
  } else {   // throw-in (taken as a pass from the touchline)
    s_.restartTeam = 1 - b.lastTeam;
    b.pos = {dm::clamp(at.x, 0.5, kPitchLength - 0.5), at.y < 0.0 ? 0.3 : kPitchWidth - 0.3, 0.0};
  }
  s_.phase = Phase::Restart;
  s_.phaseUntil = s_.tick + 4 * kHz;
}

std::vector<Event> Match::drainEvents() {
  std::vector<Event> out;
  out.swap(events_);
  return out;
}

std::uint64_t Match::hash() const {
  Hasher h;
  h.i64(s_.tick)
      .i64(static_cast<int>(s_.phase))
      .i64(s_.phaseUntil)
      .i64(s_.kickoffTeam)
      .i64(s_.restartTeam)
      .i64(s_.possessionTeam)
      .i64(s_.ownSince)
      .u64(s_.rng.state());
  for (const Player& p : s_.players) {
    h.f64(p.pos.x)
        .f64(p.pos.y)
        .f64(p.vel.x)
        .f64(p.vel.y)
        .f64(p.facing.x)
        .f64(p.facing.y)
        .i64(p.cooldown)
        .i64(p.state)
        .i64(p.ref)
        .f64(p.intent.target.x)
        .f64(p.intent.target.y)
        .i64(static_cast<int>(p.intent.action));
  }
  const Ball& b = s_.ball;
  h.f64(b.pos.x).f64(b.pos.y).f64(b.pos.z).f64(b.vel.x).f64(b.vel.y).f64(b.vel.z).i64(b.owner).i64(b.lastTouch);
  for (int t = 0; t < 2; ++t) {
    h.i64(s_.stats.goals[idx(t)]).i64(s_.stats.shots[idx(t)]).i64(s_.stats.passes[idx(t)]).i64(s_.stats.passesDone[idx(t)]);
  }
  return h.value();
}

}   // namespace masim
