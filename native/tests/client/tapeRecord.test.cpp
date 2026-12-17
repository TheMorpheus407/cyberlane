// The tape recorder on a short session that ends before the first fight: the client keeps the turn of a figure's attack
// sounds for the life of the process (audio/soundMap.cpp), so only a session without attacks records twice alike.
#include <filesystem>

#include "base/test.h"
#include "tests/client/tapeRecord.h"
#include "tests/client/tapeReplay.h"

namespace cl::client {

namespace {

TapeHand walker(base::Fn<double()> random) {
  const base::Cell<double> home(0);
  return [=](base::Record<base::Json> frame, double index) {
    const base::Array<base::Record<base::Json>> intents;
    const std::string screen = frame["screen"].asString();
    if (screen == "Home") {
      home.set(home.get() + 1);
      if (home.get() == 1) intents.push({{"type", "SetName"}, {"name", "Tape"}});
      if (home.get() == 3) intents.push({{"type", "QuickPlay"}});
    }
    if (screen == "Loading") {
      intents.push({{"type", "LoadingProgress"}, {"ready", true}});
    }
    if (screen == "Match" && base::mod(index, 45) == 0) {
      const base::Json map = frame["map"];
      const base::Json pos(
          base::JsonObject{{"x", map["width"].asNumber() / 2 + (random() - 0.5) * 16}, {"y", map["height"].asNumber() / 2 + (random() - 0.5) * 16}});
      intents.push({{"type", "MoveTo"}, {"pos", pos}, {"held", false}});
    }
    return intents;
  };
}

}  // namespace

CL_TEST("tape recorder: a session recorded twice gives the same files, and the replay passes its tape") {
  const TapeSession session{.scenario = "recorder", .hand = walker, .seconds = 10, .samples = true};
  const TapeFiles first = recordTape(session);
  writeTape(first, "recorder");
  test::equal(checkTape(recordTape(session), "recorder"), std::string());
  test::ok(base::includes(first.frames, "{\"what\": \"screen:Match\", \"f\": "), "a frame of the match is among the samples");
  replayTape("recorder", 600);
  for (const char* file : {".tape.jsonl", ".tape.jsonl.xz", ".wire.jsonl", ".frames.jsonl", ".frames.jsonl.xz"}) {
    std::filesystem::remove(base::repoPath(base::cat("native/tests/client/tapes/recorder", file)));
  }
}

}  // namespace cl::client
