// The tape "victory" recorded anew, the client against a server on the weak structures' content (tapeRecord.h,
// tapeHands.h), and held against the committed tape and wire; with CL_TAPE_RECORD set it writes them instead
// (tapes/README.md).
// One process per recording: the turn of a figure's attack sounds lives as long as the process (audio/soundMap.cpp).
#include <cstdlib>
#include <filesystem>
#include <string>

#include "base/test.h"
#include "tests/client/tapeHands.h"
#include "tests/client/tapeRecord.h"

namespace cl::client {

CL_TEST("tape victory: recorded anew, the client against the server gives the committed tape and wire") {
  const char* asked = std::getenv("CL_TAPE_RECORD");  // NOLINT(concurrency-mt-unsafe): read once, nothing sets it
  const std::string content = victoryContent();
  const TapeFiles files = recordTape(TapeSession{.scenario = "victory", .hand = victoryHand, .seconds = 300, .contentDir = content});
  std::filesystem::remove_all(content);
  if (asked != nullptr) {
    writeTape(files, "victory");
    return;
  }
  test::equal(checkTape(files, "victory"), std::string());
}

}  // namespace cl::client
