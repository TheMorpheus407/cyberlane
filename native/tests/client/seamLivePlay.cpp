// A quick match played live (see seamLivePlay.h). No frame is held against a recording here (the tapes do that,
// tape*.test.cpp): this says that client and server meet: the handshake, the room, the loading screen, the views of
// a running match, the orders. The thread's clock stays the machine's: the event loop waits by it.
#include "tests/client/seamLivePlay.h"

#include <chrono>

#include "base/inexact.h"
#include "base/test.h"
#include "client/seam/netTransport.h"
#include "client/session/client.h"
#include "net/loop.h"

namespace cl::client {

void playQuickMatch(std::string wsUrl) {
  const auto client =
      base::create<HeadlessClient>(base::make<ClientOptions>({.serverUrl = wsUrl, .transport = createNetTransport(), .store = createMemoryStore()}));

  double homeFrames = 0;
  double loadingFrames = 0;
  double matchFrames = 0;
  double loaded = 0;
  double firstTick = -1;
  double lastTick = 0;
  double mostEntities = 0;
  double structures = 0;
  double beats = 0;
  double connectedFrames = 0;
  double aliveFrames = 0;
  double moved = 0;
  double startX = 0;
  double startY = 0;
  bool asked = false;
  auto last = std::chrono::steady_clock::now();
  const double frames = 60 * 30;
  for (double i = 0; i < frames && matchFrames < 60 * 20; i++) {
    // A frame of the game: a sixtieth of a second of real time, in which the loop serves the server's sockets.
    net::runFor(1000.0 / 60);
    const auto at = std::chrono::steady_clock::now();
    const double seconds = std::chrono::duration<double>(at - last).count();
    last = at;
    const base::Record<base::Json> frame = client->advance(seconds);
    const std::string screen = frame["screen"].asString();
    if (frame["connected"].isBool() && frame["connected"].asBool()) connectedFrames++;
    if (screen == "Home") {
      homeFrames++;
      if (homeFrames == 2) client->send(base::Record<base::Json>{{"type", "SetName"}, {"name", "Live"}});
      if (homeFrames == 6 && !asked) {
        asked = true;
        // Four against four, so that more than the own Operative is in sight: the menu's Play alone would be a duel.
        client->send(base::Record<base::Json>{{"type", "ChooseMode"}, {"id", "4v4"}});
        client->send(base::Record<base::Json>{{"type", "QuickPlay"}});
      }
    }
    if (screen == "Loading") {
      loadingFrames++;
      loaded = base::min(1.0, loaded + 1.0 / 30);
      const double done = base::round(loaded * 40);
      client->send(base::Record<base::Json>{{"type", "LoadingProgress"},
                                            {"modelsDone", done},
                                            {"modelsTotal", 40},
                                            {"soundsDone", done},
                                            {"soundsTotal", 40},
                                            {"built", loaded >= 0.6 ? 1 : 0},
                                            {"warm", base::max(0.0, (loaded - 0.6) / 0.3)},
                                            {"settled", loaded >= 1},
                                            {"ready", loaded >= 1}});
    }
    if (screen != "Match") continue;
    matchFrames++;
    const double tick = frame["serverTick"].asNumber();
    if (firstTick < 0) firstTick = tick;
    lastTick = tick;
    const base::JsonArray entities = frame["entities"].asArray();
    mostEntities = base::max(mostEntities, entities.length());
    structures = base::max(structures, frame["structures"].asArray().length());
    beats += frame["events"].asArray().length();
    const double selfId = frame["self"]["entity"].asNumber();
    for (const auto& e : entities) {
      if (e["id"].asNumber() != selfId) continue;
      aliveFrames++;
      const double x = e["pos"]["x"].asNumber();
      const double y = e["pos"]["y"].asNumber();
      if (aliveFrames == 1) {
        startX = x;
        startY = y;
      }
      moved = base::max(moved, base::inexact::hypot(x - startX, y - startY));
    }
    if (base::mod(matchFrames, 45) == 1) {
      const double cx = frame["map"]["width"].asNumber() / 2;
      const double cy = frame["map"]["height"].asNumber() / 2;
      client->send(base::Record<base::Json>{{"type", "AttackMoveMode"}, {"on", true}});
      client->send(
          base::Record<base::Json>{{"type", "AttackMoveTo"}, {"pos", base::Json(base::Record<base::Json>{{"x", cx}, {"y", cy}})}, {"target", -1}});
    }
  }
  test::ok(connectedFrames > 0, base::cat("the client connected (", connectedFrames, " frames)"));
  test::ok(loadingFrames > 0, base::cat("the match loaded (", loadingFrames, " frames of the loading screen)"));
  test::ok(matchFrames >= 60 * 20, base::cat("twenty seconds of the match were played (", matchFrames, " frames)"));
  test::ok(lastTick - firstTick > 400, base::cat("the server's tick went on (from ", firstTick, " to ", lastTick, ")"));
  test::ok(mostEntities >= 2, base::cat("units are in the frame (", mostEntities, " at most)"));
  test::ok(structures >= 4, base::cat("structures are in the frame (", structures, ")"));
  test::ok(aliveFrames > 60 * 10, base::cat("the own Operative is listed (", aliveFrames, " frames)"));
  test::ok(moved > 5, base::cat("the own Operative walked where it was sent (", moved, " m from its start)"));
  test::ok(beats > 0, base::cat("beats were handed out (", beats, ")"));
}

}  // namespace cl::client
