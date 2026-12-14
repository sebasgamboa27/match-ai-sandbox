#pragma once
// The debug viewer: owns a Match, steps it on a fixed clock, draws the pitch and the
// inspection panels with Dear ImGui. Platform setup lives in main.cpp.
#include <cstdint>
#include <deque>
#include <memory>
#include <vector>

#include "ai/flat_brain.h"
#include "ai/utility_brain.h"
#include "sim/match.h"

namespace masim::viewer {

struct Layers {
  bool labels = true;
  bool targets = true;
  bool prediction = true;
  bool control = false;   // pitch-control (influence) map
  bool passes = true;
};

class Viewer {
 public:
  explicit Viewer(std::uint64_t seed);

  /// Advance by real time `dt` seconds (respects pause and speed).
  void update(double dt);
  /// Advance exactly `ticks` ticks regardless of pause (used by capture mode).
  void advance(int ticks);
  /// Build the whole UI for this frame.
  void draw();

  int tick() const { return match_->state().tick; }
  void select(int id) { selected_ = id; }
  Layers& layers() { return layers_; }

 private:
  void restart();
  void stepOnce();
  void scrubTo(int tick);
  void drawPitch();
  void drawControlPanel();
  void drawPlayerPanel();
  void drawKeeperPanel();
  void drawEventsPanel();

  std::uint64_t seed_;
  int homeBrain_ = 0, awayBrain_ = 0;   // 0 utility, 1 flat
  FlatBrain flat_;
  UtilityBrain utility_;
  std::unique_ptr<Match> match_;
  std::vector<MatchState> snapshots_;   // every kSnapEvery ticks from kick-off, for the scrubber
  int maxTick_ = 0;
  bool paused_ = false;
  double speed_ = 1.0;
  double acc_ = 0.0;
  int selected_ = -1;
  Layers layers_;
  std::deque<Event> events_;
};

}   // namespace masim::viewer
