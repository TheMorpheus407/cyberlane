// The tape "skirmish" recorded anew, the client against the server (tapeRecord.h, tapeHands.h), and held against the
// committed tape and wire; with CL_TAPE_RECORD set it writes them instead, with CL_TAPE_RECORD=frames also the frames
// (tapes/README.md). The committed frames are an older session's than the tape: they are written only when asked for.
// One process per recording: the turn of a figure's attack sounds lives as long as the process (audio/soundMap.cpp).
#include <cstdlib>
#include <string>

#include "base/test.h"
#include "tests/client/tapeHands.h"
#include "tests/client/tapeRecord.h"

namespace cl::client {

CL_TEST("tape skirmish: recorded anew, the client against the server gives the committed tape and wire") {
  const char* asked = std::getenv("CL_TAPE_RECORD");  // NOLINT(concurrency-mt-unsafe): read once, nothing sets it
  const bool frames = asked != nullptr && std::string(asked) == "frames";
  const TapeFiles files = recordTape(TapeSession{.scenario = "skirmish", .hand = skirmishHand, .samples = frames});
  if (asked != nullptr) {
    writeTape(files, "skirmish");
    return;
  }
  test::equal(checkTape(files, "skirmish"), std::string());
}

}  // namespace cl::client
