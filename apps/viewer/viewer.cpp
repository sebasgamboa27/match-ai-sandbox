#include "viewer.h"

#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <string>

#include "ai/fsm.h"
#include "imgui.h"
#include "sim/formation.h"

namespace masim::viewer {

namespace {

constexpr int kSnapEvery = 300;   // ticks between scrubber snapshots (5 s)
constexpr float kPanelW = 390.0f;
constexpr double kMargin = 4.0;   // metres of run-off drawn around the pitch

// colours: home = wine, away = yellow (same palette as sebasgamboa27.github.io)
constexpr ImU32 kGrassA = IM_COL32(44, 22, 50, 255);
constexpr ImU32 kGrassB = IM_COL32(52, 26, 58, 255);
constexpr ImU32 kLine = IM_COL32(245, 225, 238, 170);
constexpr ImU32 kHome = IM_COL32(140, 33, 95, 255);
constexpr ImU32 kHomeGk = IM_COL32(220, 170, 203, 255);
constexpr ImU32 kAway = IM_COL32(232, 194, 63, 255);
constexpr ImU32 kAwayGk = IM_COL32(36, 32, 42, 255);
constexpr ImU32 kAccent = IM_COL32(220, 170, 203, 255);

const char* kBrains[] = {"utility", "flat"};

struct Mapper {
  ImVec2 origin;
  float scale = 1.0f;
  ImVec2 operator()(Vec2 p) const {
    return {origin.x + static_cast<float>(p.x) * scale, origin.y + static_cast<float>(p.y) * scale};
  }
  float m(double metres) const { return static_cast<float>(metres) * scale; }
};

ImU32 withAlpha(ImU32 c, float a) { return (c & 0x00FFFFFFu) | (static_cast<ImU32>(std::clamp(a, 0.0f, 1.0f) * 255.0f) << 24); }

void clock(int tick, char* buf, std::size_t n) {
  const int s = tick / kHz;
  std::snprintf(buf, n, "%02d:%02d", s / 60, s % 60);
}

}   // namespace

Viewer::Viewer(std::uint64_t seed) : seed_(seed) { restart(); }

void Viewer::restart() {
  const Brain* b[] = {&utility_, &flat_};
  match_ = std::make_unique<Match>(seed_, b[homeBrain_], b[awayBrain_]);
  snapshots_.assign(1, match_->state());
  maxTick_ = 0;
  acc_ = 0.0;
  events_.clear();
  match_->inspect();
}

void Viewer::stepOnce() {
  match_->step();
  for (const Event& e : match_->drainEvents()) {
    events_.push_front(e);
    if (events_.size() > 40) events_.pop_back();
  }
  const int t = match_->state().tick;
  if (t % kSnapEvery == 0 && t / kSnapEvery == static_cast<int>(snapshots_.size())) snapshots_.push_back(match_->state());
  maxTick_ = std::max(maxTick_, t);
}

void Viewer::advance(int ticks) {
  for (int i = 0; i < ticks; ++i) stepOnce();
}

void Viewer::update(double dt) {
  if (paused_) return;
  acc_ += dt * speed_ * kHz;
  int n = 0;
  while (acc_ >= 1.0 && n < 64) {
    stepOnce();
    acc_ -= 1.0;
    ++n;
  }
  if (n == 64) acc_ = 0.0;
}

void Viewer::scrubTo(int target) {
  const std::size_t k = std::min(static_cast<std::size_t>(target / kSnapEvery), snapshots_.size() - 1);
  match_->restore(snapshots_[k]);
  while (match_->state().tick < target) {
    match_->step();
    match_->drainEvents();
  }
  events_.clear();
  match_->inspect();
}

void Viewer::draw() {
  drawPitch();
  const ImVec2 disp = ImGui::GetIO().DisplaySize;
  ImGui::SetNextWindowPos({disp.x - kPanelW, 0.0f});
  ImGui::SetNextWindowSize({kPanelW, disp.y});
  ImGui::Begin("Inspector", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse);
  drawControlPanel();
  drawPlayerPanel();
  drawKeeperPanel();
  drawEventsPanel();
  ImGui::End();
}

void Viewer::drawPitch() {
  const MatchState& s = match_->state();
  const ImVec2 disp = ImGui::GetIO().DisplaySize;
  ImGui::SetNextWindowPos({0.0f, 0.0f});
  ImGui::SetNextWindowSize({disp.x - kPanelW, disp.y});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.0f, 0.0f});
  ImGui::Begin("Pitch", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoScrollWithMouse);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  const ImVec2 avail = ImGui::GetContentRegionAvail();
  const float scale =
      std::min(avail.x / static_cast<float>(kPitchLength + 2 * kMargin), avail.y / static_cast<float>(kPitchWidth + 2 * kMargin));
  const ImVec2 size{static_cast<float>(kPitchLength + 2 * kMargin) * scale,
                    static_cast<float>(kPitchWidth + 2 * kMargin) * scale};
  const Mapper M{{p0.x + (avail.x - size.x) / 2 + static_cast<float>(kMargin) * scale,
                  p0.y + (avail.y - size.y) / 2 + static_cast<float>(kMargin) * scale},
                 scale};
  dl->AddRectFilled(p0, {p0.x + avail.x, p0.y + avail.y}, IM_COL32(18, 8, 22, 255));
  dl->AddRectFilled(M({-kMargin, -kMargin}), M({kPitchLength + kMargin, kPitchWidth + kMargin}), kGrassA, M.m(1.0));
  for (int i = 0; i < 14; i += 2) dl->AddRectFilled(M({i * 7.5, 0.0}), M({(i + 1) * 7.5, kPitchWidth}), kGrassB);

  // pitch control: who would get to each spot first (time to reach at top speed)
  if (layers_.control) {
    constexpr double cell = 2.5;
    for (int ix = 0; ix * cell < kPitchLength; ++ix) {
      for (int iy = 0; iy * cell < kPitchWidth; ++iy) {
        const double x = ix * cell, y = iy * cell;
        const Vec2 q{x + cell / 2, y + cell / 2};
        double t0 = 1e9, t1 = 1e9;
        for (const Player& p : s.players) {
          const double t = dist(p.pos, q) / p.maxSpeed;
          (p.team == 0 ? t0 : t1) = std::min(p.team == 0 ? t0 : t1, t);
        }
        const double c = 1.0 / (1.0 + std::exp(-(t1 - t0) * 3.0));   // 1 = home controls
        const float a = static_cast<float>(std::abs(c - 0.5) * 2.0) * 0.45f;
        dl->AddRectFilled(M({x, y}), M({std::min(x + cell, kPitchLength), std::min(y + cell, kPitchWidth)}),
                          withAlpha(c > 0.5 ? kHome : kAway, a));
      }
    }
  }

  // lines
  const float lw = std::max(1.0f, M.m(0.12));
  dl->AddRect(M({0, 0}), M({kPitchLength, kPitchWidth}), kLine, 0.0f, 0, lw);
  dl->AddLine(M({kPitchLength / 2, 0}), M({kPitchLength / 2, kPitchWidth}), kLine, lw);
  dl->AddCircle(M({kPitchLength / 2, kPitchWidth / 2}), M.m(9.15), kLine, 48, lw);
  for (int side = 0; side < 2; ++side) {
    const double x0 = side == 0 ? 0.0 : kPitchLength, dir = side == 0 ? 1.0 : -1.0;
    dl->AddRect(M({x0, 34.0 - kBoxHalfWidth}), M({x0 + dir * kBoxDepth, 34.0 + kBoxHalfWidth}), kLine, 0.0f, 0, lw);
    dl->AddRect(M({x0, 34.0 - 9.16}), M({x0 + dir * 5.5, 34.0 + 9.16}), kLine, 0.0f, 0, lw);
    dl->AddRectFilled(M({x0 - dir * 1.5, 34.0 - kGoalHalfWidth}), M({x0, 34.0 + kGoalHalfWidth}), IM_COL32(255, 255, 255, 60));
    dl->AddRect(M({x0 - dir * 1.5, 34.0 - kGoalHalfWidth}), M({x0, 34.0 + kGoalHalfWidth}), IM_COL32(255, 255, 255, 220), 0.0f, 0,
                lw * 1.5f);
  }

  // ball prediction (free flight) and the pass in flight
  if (layers_.prediction && s.ball.owner < 0) {
    std::array<Vec3, 180> pred{};
    predictBall(s.ball, static_cast<int>(pred.size()), pred.data());
    std::array<ImVec2, 60> pts{};
    for (std::size_t i = 0; i < pts.size(); ++i) pts[i] = M(pred[i * 3].xy());
    dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), IM_COL32(127, 212, 255, 150), 0, std::max(1.0f, M.m(0.15)));
  }
  if (layers_.passes && s.pass.from >= 0 && s.pass.to >= 0) {
    dl->AddLine(M(s.players[static_cast<std::size_t>(s.pass.from)].pos), M(s.players[static_cast<std::size_t>(s.pass.to)].pos),
                withAlpha(kAccent, 0.5f), std::max(1.0f, M.m(0.2)));
  }

  // players
  for (const Player& p : s.players) {
    const bool sel = p.id == selected_;
    const ImVec2 c = M(p.pos);
    if (layers_.targets && (sel || selected_ < 0)) {
      const ImVec2 t = M(p.intent.target);
      dl->AddLine(c, t, p.intent.chase ? IM_COL32(127, 212, 255, 140) : IM_COL32(255, 255, 255, sel ? 160 : 45),
                  sel ? 2.0f : 1.0f);
      if (p.intent.action == Action::Pass || p.intent.action == Action::Shoot || p.intent.action == Action::Clear) {
        dl->AddLine(c, M(p.intent.kickTarget), IM_COL32(255, 107, 107, 200), 2.0f);
      }
    }
    const ImU32 fill = p.team == 0 ? (p.role == Role::GK ? kHomeGk : kHome) : (p.role == Role::GK ? kAwayGk : kAway);
    const float r = M.m(0.95);
    if (sel) dl->AddCircle(c, r + M.m(0.7), kAccent, 32, 2.5f);
    dl->AddCircleFilled(c, r, fill, 24);
    dl->AddCircle(c, r, IM_COL32(0, 0, 0, 140), 24, 1.0f);
    dl->AddLine(c, M(p.pos + p.facing * 1.4), IM_COL32(255, 255, 255, 200), 1.5f);
    char num[4];
    std::snprintf(num, sizeof num, "%d", p.slot + 1);
    const ImVec2 ts = ImGui::CalcTextSize(num);
    const ImU32 ink = (p.team == 1 && p.role != Role::GK) || (p.team == 0 && p.role == Role::GK) ? IM_COL32(30, 10, 28, 255)
                                                                                                 : IM_COL32(255, 255, 255, 255);
    dl->AddText({c.x - ts.x / 2, c.y - ts.y / 2}, ink, num);
    if (layers_.labels) {
      const char* st = match_->debug(p.team).players[static_cast<std::size_t>(p.slot)].state;
      const ImVec2 ls = ImGui::CalcTextSize(st);
      dl->AddText({c.x - ls.x / 2, c.y + r + 1.0f}, p.team == 0 ? kAccent : kAway, st);
    }
  }

  // ball: shadow on the ground, ball lifted by its height
  const ImVec2 bg = M(s.ball.pos.xy());
  const ImVec2 bb{bg.x, bg.y - M.m(s.ball.pos.z)};
  dl->AddCircleFilled(bg, M.m(0.4), IM_COL32(0, 0, 0, 110), 16);
  dl->AddCircleFilled(bb, M.m(0.42), IM_COL32(255, 255, 255, 255), 16);
  dl->AddCircle(bb, M.m(0.42), IM_COL32(0, 0, 0, 200), 16, 1.0f);

  // scoreboard
  char t[16], sb[96];
  clock(s.tick, t, sizeof t);
  std::snprintf(sb, sizeof sb, "  HOME %d - %d AWAY   %s  ", s.stats.goals[0], s.stats.goals[1], t);
  dl->AddRectFilled({p0.x + 12, p0.y + 10}, {p0.x + 24 + ImGui::CalcTextSize(sb).x, p0.y + 34}, IM_COL32(12, 5, 14, 220), 6.0f);
  dl->AddText({p0.x + 18, p0.y + 14}, IM_COL32(255, 255, 255, 255), sb);

  // click a player to inspect them
  ImGui::InvisibleButton("pitch", avail);
  if (ImGui::IsItemClicked()) {
    const ImVec2 mp = ImGui::GetMousePos();
    const Vec2 w{(mp.x - M.origin.x) / M.scale, (mp.y - M.origin.y) / M.scale};
    int best = -1;
    double bd = 2.5;
    for (const Player& p : s.players) {
      if (dist(p.pos, w) < bd) {
        bd = dist(p.pos, w);
        best = p.id;
      }
    }
    selected_ = best;
  }
  ImGui::End();
  ImGui::PopStyleVar();
}

void Viewer::drawControlPanel() {
  const MatchState& s = match_->state();
  if (!ImGui::CollapsingHeader("Match", ImGuiTreeNodeFlags_DefaultOpen)) return;
  ImGui::SetNextItemWidth(140);
  ImGui::InputScalar("seed", ImGuiDataType_U64, &seed_);
  ImGui::SameLine();
  if (ImGui::Button("Restart")) restart();
  ImGui::SetNextItemWidth(110);
  if (ImGui::Combo("home", &homeBrain_, kBrains, 2)) restart();
  ImGui::SameLine();
  ImGui::SetNextItemWidth(110);
  if (ImGui::Combo("away", &awayBrain_, kBrains, 2)) restart();

  if (ImGui::Button(paused_ ? "Play" : "Pause", {70, 0})) paused_ = !paused_;
  ImGui::SameLine();
  ImGui::BeginDisabled(!paused_);
  if (ImGui::Button("Step")) {
    stepOnce();
    match_->inspect();
  }
  ImGui::EndDisabled();
  for (double sp : {0.25, 0.5, 1.0, 2.0, 4.0}) {
    ImGui::SameLine();
    char lbl[16];
    std::snprintf(lbl, sizeof lbl, "%gx", sp);
    if (ImGui::RadioButton(lbl, speed_ == sp)) speed_ = sp;
  }

  int t = s.tick;
  ImGui::SetNextItemWidth(-1);
  if (ImGui::SliderInt("##scrub", &t, 0, std::max(maxTick_, 1), "replay  tick %d")) {
    paused_ = true;
    scrubTo(t);
  }
  ImGui::TextDisabled("Scrubbing re-simulates from the nearest snapshot (every 5 s). Same seed, same match.");

  char hash[32];
  std::snprintf(hash, sizeof hash, "%016" PRIx64, match_->hash());
  ImGui::Text("tick %d   phase %d   hash %s", s.tick, static_cast<int>(s.phase), hash);

  if (ImGui::BeginTable("stats", 3, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_RowBg)) {
    auto row = [](const char* name, int a, int b) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(name);
      ImGui::TableNextColumn();
      ImGui::Text("%d", a);
      ImGui::TableNextColumn();
      ImGui::Text("%d", b);
    };
    ImGui::TableSetupColumn("");
    ImGui::TableSetupColumn("home");
    ImGui::TableSetupColumn("away");
    ImGui::TableHeadersRow();
    row("goals", s.stats.goals[0], s.stats.goals[1]);
    row("shots", s.stats.shots[0], s.stats.shots[1]);
    row("passes", s.stats.passes[0], s.stats.passes[1]);
    row("completed", s.stats.passesDone[0], s.stats.passesDone[1]);
    row("tackles", s.stats.tackles[0], s.stats.tackles[1]);
    const int poss = std::max(1, s.stats.possession[0] + s.stats.possession[1]);
    row("possession %", 100 * s.stats.possession[0] / poss, 100 * s.stats.possession[1] / poss);
    ImGui::EndTable();
  }
  ImGui::Checkbox("states", &layers_.labels);
  ImGui::SameLine();
  ImGui::Checkbox("targets", &layers_.targets);
  ImGui::SameLine();
  ImGui::Checkbox("ball path", &layers_.prediction);
  ImGui::Checkbox("pitch control", &layers_.control);
  ImGui::SameLine();
  ImGui::Checkbox("passes", &layers_.passes);
}

void Viewer::drawPlayerPanel() {
  if (!ImGui::CollapsingHeader("Player", ImGuiTreeNodeFlags_DefaultOpen)) return;
  if (selected_ < 0) {
    ImGui::TextDisabled("Click a player on the pitch.");
    return;
  }
  const Player& p = match_->state().players[static_cast<std::size_t>(selected_)];
  const PlayerDebug& d = match_->debug(p.team).players[static_cast<std::size_t>(p.slot)];
  static const char* kRoles[] = {"GK", "DEF", "MID", "FWD"};
  ImGui::Text("%s #%d  %s   brain: %s", p.team == 0 ? "HOME" : "AWAY", p.slot + 1, kRoles[static_cast<int>(p.role)],
              match_->brain(p.team) ? std::string(match_->brain(p.team)->name()).c_str() : "-");
  ImGui::Text("state: %s", d.state);
  ImGui::Text("speed %.1f / %.1f m/s", len(p.vel), p.maxSpeed);
  if (d.nOptions > 0) ImGui::SeparatorText("utility");
  for (int i = 0; i < d.nOptions; ++i) {
    const OptionScore& o = d.options[static_cast<std::size_t>(i)];
    char lbl[48];
    std::snprintf(lbl, sizeof lbl, "%s  %.2f", o.label, o.score);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, i == 0 ? ImVec4(0.86f, 0.67f, 0.80f, 1.0f) : ImVec4(0.55f, 0.13f, 0.37f, 1.0f));
    ImGui::ProgressBar(std::clamp(o.score, 0.0f, 1.0f), {-1, 0}, lbl);
    ImGui::PopStyleColor();
  }
  if (ImGui::Button("Deselect")) selected_ = -1;
}

void Viewer::drawKeeperPanel() {
  if (!ImGui::CollapsingHeader("Keeper behaviour tree", ImGuiTreeNodeFlags_DefaultOpen)) return;
  const int team = selected_ >= 0 ? match_->state().players[static_cast<std::size_t>(selected_)].team : 0;
  ImGui::TextDisabled("%s keeper (select a player to switch team)", team == 0 ? "home" : "away");
  const BtTrace& tr = match_->debug(team).keeper;
  for (int i = 0; i < tr.n; ++i) {
    const BtNode& n = tr.nodes[static_cast<std::size_t>(i)];
    const ImVec4 col = n.status == 'S'   ? ImVec4(0.62f, 0.90f, 0.63f, 1.0f)
                       : n.status == 'F' ? ImVec4(0.85f, 0.45f, 0.45f, 1.0f)
                                         : ImVec4(0.6f, 0.6f, 0.6f, 1.0f);
    ImGui::Dummy({static_cast<float>(n.depth) * 16.0f, 0.0f});
    ImGui::SameLine();
    ImGui::TextColored(col, "%s %s", n.status == 'S' ? "ok  " : n.status == 'F' ? "fail" : "    ", n.name);
  }
}

void Viewer::drawEventsPanel() {
  if (!ImGui::CollapsingHeader("Events")) return;
  for (const Event& e : events_) {
    char t[16];
    clock(e.tick, t, sizeof t);
    ImGui::Text("%s  %-12s %d  %d", t, eventName(e.type), e.a, e.b);
  }
}

}   // namespace masim::viewer
