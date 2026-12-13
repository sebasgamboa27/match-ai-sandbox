#pragma once
// Simulation constants. Units: metres, seconds, m/s.

namespace masim {

// --- time ------------------------------------------------------------------
inline constexpr int kHz = 60;                 // physics / movement ticks per second
inline constexpr double kDt = 1.0 / kHz;
inline constexpr int kDecideEvery = 15;        // AI decisions every 15 ticks = 4 times a second

// --- pitch -----------------------------------------------------------------
inline constexpr double kPitchLength = 105.0;
inline constexpr double kPitchWidth = 68.0;
inline constexpr double kGoalHalfWidth = 3.66;
inline constexpr double kGoalHeight = 2.44;
inline constexpr double kBoxDepth = 16.5;
inline constexpr double kBoxHalfWidth = 20.16;

// --- teams -----------------------------------------------------------------
inline constexpr int kPerTeam = 11;
inline constexpr int kPlayers = 2 * kPerTeam;

// --- ball ------------------------------------------------------------------
inline constexpr double kGravity = 9.81;
inline constexpr double kRollDecel = 0.9;       // rolling resistance on grass, m/s^2
inline constexpr double kAirDrag = 0.012;       // quadratic drag: a = -k |v| v  (1/m)
inline constexpr double kRestitution = 0.55;    // vertical speed kept on a bounce
inline constexpr double kBounceGrip = 0.85;     // horizontal speed kept on a bounce
inline constexpr double kStopBounce = 1.0;      // below this vertical speed the ball stops bouncing

// --- control & contests ------------------------------------------------------
inline constexpr double kControlRadius = 0.9;   // a player can take a loose ball this close…
inline constexpr double kControlHeight = 1.3;   // …and this low…
inline constexpr double kControlMaxSpeed = 20.0;  // …if it isn't moving faster than this
inline constexpr double kDribbleOffset = 0.7;   // ball sits this far in front of the carrier
inline constexpr double kTackleRadius = 1.6;
inline constexpr double kTackleChance = 0.02;   // per tick, at point-blank range
inline constexpr int kKickCooldown = 18;        // ticks before the kicker can touch it again
inline constexpr int kTackledCooldown = 30;

// --- movement ----------------------------------------------------------------
inline constexpr double kSlowRadius = 3.0;      // arrive: start braking this far from the target
inline constexpr double kSeparationRadius = 2.0;
inline constexpr double kSeparationGain = 6.0;

// --- flow ------------------------------------------------------------------
inline constexpr int kKickoffPause = 60;        // ticks frozen before a kick-off
inline constexpr int kGoalPause = 120;          // ticks of celebration after a goal

}  // namespace masim
