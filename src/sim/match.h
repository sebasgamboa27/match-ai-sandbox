#pragma once
#include <array>
#include <cstdint>
#include <vector>

#include "ai/brain.h"
#include "sim/ball.h"
#include "sim/config.h"
#include "sim/player.h"
#include "sim/rng.h"

namespace masim {

enum class Phase : std::uint8_t { Kickoff, Play, Restart, Goal };

struct Stats {
  std::array<int, 2> goals{};
  std::array<int, 2> shots{};
  std::array<int, 2> onTarget{};
  std::array<int, 2> passes{};
  std::array<int, 2> passesDone{};
  std::array<int, 2> tackles{};
  std::array<int, 2> possession{};   // ticks in control
  constexpr bool operator==(const Stats&) const = default;
};

struct PassInFlight {
  int from = -1;
  int to = -1;
  int team = -1;
  constexpr bool operator==(const PassInFlight&) const = default;
};

/// Everything that defines the match. Plain value type: copy it to snapshot, assign to restore.
struct MatchState {
  std::uint64_t seed = 0;
  int tick = 0;
  Phase phase = Phase::Kickoff;
  int phaseUntil = 0;
  int kickoffTeam = 0;
  int restartTeam = -1;
  int possessionTeam = -1;
  int ownSince = 0;          // tick the current owner took the ball
  bool rethink = true;       // run the brains on the next tick (after a change of possession)
  std::array<Player, kPlayers> players{};
  Ball ball{};
  Pcg32 rng{};
  Stats stats{};
  PassInFlight pass{};

  constexpr bool operator==(const MatchState&) const = default;
};

enum class EventType : std::uint8_t { Kickoff, Pass, Received, Intercepted, Shot, Goal, Tackle, Out, Save };
struct Event {
  int tick = 0;
  EventType type = EventType::Kickoff;
  int a = -1;   // main player
  int b = -1;   // other player / team
};
const char* eventName(EventType t);

class Match {
 public:
  Match(std::uint64_t seed, const Brain* home, const Brain* away);

  /// Advance exactly one tick (1/60 s).
  void step();
  /// FNV-1a over the whole state; equal hashes mean bit-identical matches.
  std::uint64_t hash() const;

  const MatchState& state() const { return s_; }
  void restore(const MatchState& s) { s_ = s; }
  const TeamDebug& debug(int team) const { return debug_[static_cast<std::size_t>(team)]; }
  std::vector<Event> drainEvents();
  void setBrains(const Brain* home, const Brain* away) { brains_ = {home, away}; }
  const Brain* brain(int team) const { return brains_[static_cast<std::size_t>(team)]; }
  /// Re-run the brains on the current state to refresh debug(), without changing anything.
  void inspect();

 private:
  void setupPlayers();
  void kickoff(int team);
  void decide();
  void act(Player& p);
  void kick(Player& p);
  void move();
  void moveBall();
  void contest();
  void control();
  void checkOut();
  void emit(EventType t, int a = -1, int b = -1) { events_.push_back({s_.tick, t, a, b}); }

  MatchState s_{};
  std::array<const Brain*, 2> brains_{};
  std::array<TeamDebug, 2> debug_{};
  std::vector<Event> events_;
};

}  // namespace masim
