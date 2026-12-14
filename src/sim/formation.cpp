#include "sim/formation.h"

namespace masim {

const std::array<SlotDef, kPerTeam> kFormation = {{
    {{5.0, 34.0}, Role::GK},
    {{20.0, 10.0}, Role::DEF},
    {{18.0, 26.0}, Role::DEF},
    {{18.0, 42.0}, Role::DEF},
    {{20.0, 58.0}, Role::DEF},
    {{38.0, 10.0}, Role::MID},
    {{35.0, 27.0}, Role::MID},
    {{35.0, 41.0}, Role::MID},
    {{38.0, 58.0}, Role::MID},
    {{52.0, 28.0}, Role::FWD},
    {{52.0, 40.0}, Role::FWD},
}};

Vec2 toTeam(int team, Vec2 p) { return team == 0 ? p : Vec2{kPitchLength - p.x, kPitchWidth - p.y}; }

Vec2 shapeSlot(int team, int slot, Vec2 ball, bool inPossession) {
  const SlotDef& d = kFormation[static_cast<std::size_t>(slot)];
  const Vec2 b = toTeam(team, ball);   // ball in this team's frame
  const double progress = dm::clamp((b.x - 35.0) / 50.0, -1.0, 1.0);
  Vec2 s = d.base;
  if (d.role == Role::GK) {
    s.x = 5.0 + dm::clamp((b.x - 30.0) * 0.08, 0.0, 6.0);
    s.y = 34.0 + (b.y - 34.0) * 0.12;
    return toTeam(team, s);
  }
  const double roleK = d.role == Role::FWD ? 0.55 : d.role == Role::MID ? 0.9 : 1.0;
  const double push = (inPossession ? 24.0 : 16.0) * progress * roleK;
  s.x += push + (inPossession ? 6.0 : -2.0);
  // squeeze between lines when defending, stretch when attacking
  const double mid = 34.0;
  const double width = inPossession ? 1.1 : 0.8;
  s.y = mid + (s.y - mid) * width + (b.y - mid) * (inPossession ? 0.15 : 0.3);
  s.x = dm::clamp(s.x, 3.0, kPitchLength - 3.0);
  s.y = dm::clamp(s.y, 2.0, kPitchWidth - 2.0);
  return toTeam(team, s);
}

}   // namespace masim
