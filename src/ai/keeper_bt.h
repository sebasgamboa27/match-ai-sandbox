#pragma once
#include "ai/brain.h"
#include "ai/view.h"

namespace masim {

/// Goalkeeper behaviour tree (re-evaluated from the root at every decision):
///
///   Selector "keeper"
///   ├─ Sequence "has ball → distribute"   [has ball?] [pick a pass, else clear]
///   ├─ Sequence "shot → save line"        [ball heading inside the frame?] [move to the crossing point]
///   ├─ Sequence "loose in box → claim"    [loose ball in my box?] [I'm first to it?] [chase it]
///   └─ Action   "position"                on the ball–goal line, further out as the ball comes closer
///
/// Every node it visits is written to `trace` with its result, for the viewer.
Intent keeperBehaviour(const View& v, const Player& gk, int firstToBall, BtTrace& trace, PlayerDebug& dbg);

}   // namespace masim
