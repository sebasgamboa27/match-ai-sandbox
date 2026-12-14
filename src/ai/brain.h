#pragma once
// A Brain decides what a whole team wants to do. It is a pure function of the match state:
// no hidden state, no wall-clock, randomness only from a stream seeded by (seed, tick, team).
// That keeps the match deterministic and lets the viewer copy/restore MatchState freely.
#include <array>
#include <string_view>

#include "sim/config.h"
#include "sim/player.h"

namespace masim {

struct MatchState;

/// What a brain reports for the viewer (not part of the simulation state).
struct OptionScore {
  const char* label = "";
  float score = 0.0f;
};
struct PlayerDebug {
  const char* state = "-";
  std::array<OptionScore, 8> options{};
  int nOptions = 0;
  void add(const char* label, double score) {
    if (nOptions < static_cast<int>(options.size()))
      options[static_cast<std::size_t>(nOptions++)] = {label, static_cast<float>(score)};
  }
};
struct BtNode {
  const char* name = "";
  int depth = 0;
  char status = ' ';   // 'S' success, 'F' failure, 'R' running, ' ' not reached
};
struct BtTrace {
  std::array<BtNode, 32> nodes{};
  int n = 0;
  int push(const char* name, int depth) {
    if (n >= static_cast<int>(nodes.size())) return n - 1;
    nodes[static_cast<std::size_t>(n)] = {name, depth, ' '};
    return n++;
  }
};
struct TeamDebug {
  std::array<PlayerDebug, kPerTeam> players{};
  BtTrace keeper{};
};

class Brain {
 public:
  virtual ~Brain() = default;
  virtual std::string_view name() const = 0;
  /// Fill one Intent per player of `team` (index = slot).
  virtual void decide(const MatchState& s, int team, std::array<Intent, kPerTeam>& out, TeamDebug& dbg) const = 0;
};

}   // namespace masim
