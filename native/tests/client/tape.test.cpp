// The client against its tape "skirmish" (tapeReplay.cpp): a quick match against bots with a build order, the shop,
// the editor, a death and the respawn.
// One process per tape: what the browser client keeps for the life of its page (the turn of a figure's three attack
// sounds, audio/soundMap.ts) starts where the recording started.
#include "base/test.h"
#include "tests/client/tapeReplay.h"

namespace cl::client {

CL_TEST("tape skirmish: the messages sent and every part of every frame are the reference client's") {
  replayTape("skirmish", 7200);
}

}  // namespace cl::client
