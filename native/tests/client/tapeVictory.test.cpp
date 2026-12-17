// The client against its tape "victory" (tapeReplay.cpp): a duel chosen by mode, won, the result read and left, the
// room left for the home screen.
// One process per tape: what the browser client keeps for the life of its page (the turn of a figure's three attack
// sounds, audio/soundMap.ts) starts where the recording started.
#include "base/test.h"
#include "tests/client/tapeReplay.h"

namespace cl::client {

CL_TEST("tape victory: a duel won, the result read and left, frame for frame the reference client's") {
  // 7,575 frames since the Cores stand at the plazas' front (2026-11-25): the duel is won sooner than in the tape before (7,972).
  replayTape("victory", 7500);
}

}  // namespace cl::client
