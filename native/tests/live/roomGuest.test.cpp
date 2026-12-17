// A second player of a room on a machine that cannot draw a second game: the client's logic alone (the library the
// game links), over the real network, with its frames as the proof. It connects to the host's match server, types the
// room's code and joins ("With friends", "Join"), sits in the host's room and stays until the host starts the match;
// every step is a line of its output.
//
// It runs only where it is asked to: CL_ROOM_GUEST=<the host's ws:// address> and CL_ROOM_CODE=<the room's code>.
// Without them the test passes and does nothing (the build machine's test run hosts no room).
//
//     CL_CONTENT=<content> CL_ROOM_GUEST=ws://127.0.0.1:8787/ws CL_ROOM_CODE=ABCD t.live.roomGuest
#include <cstdlib>

#include "base/test.h"
#include "client/seam/netTransport.h"
#include "client/session/client.h"
#include "net/loop.h"

namespace cl::client {

CL_TEST("room: a second player joins the host's room by its code and stays until the match starts") {
  const char* url = std::getenv("CL_ROOM_GUEST");  // NOLINT(concurrency-mt-unsafe)
  const char* code = std::getenv("CL_ROOM_CODE");  // NOLINT(concurrency-mt-unsafe)
  if (url == nullptr || code == nullptr || std::string(url).empty()) {
    test::ok(true, "not asked for (CL_ROOM_GUEST names the server, CL_ROOM_CODE the room)");
    return;
  }
  using Frame = base::Record<base::Json>;
  const auto say = [](std::string line) {
    base::consoleLog(base::cat("guest: ", line));
  };
  const auto client = base::create<HeadlessClient>(base::make<ClientOptions>(
      {.serverUrl = std::string(url), .transport = createNetTransport(), .store = createMemoryStore(), .name = "Guest box"}));
  Frame frame;
  const auto until = [&](double seconds, const std::function<bool()>& done) {
    for (double i = 0; i < seconds * 60; i++) {
      net::runFor(1000.0 / 60);
      frame = client->advance(1.0 / 60);
      if (done()) return true;
    }
    return false;
  };
  const auto humans = [&] {
    std::string names;
    const base::Json room = frame.get("room").orElse(base::Json{});
    if (!room.isObject()) return names;
    for (const auto& team : room["model"]["teams"].asArray()) {
      for (const auto& seat : team["seats"].asArray()) {
        if (!base::startsWith(seat["name"].asString(), "Bot · "))
          names = base::cat(names, names.empty() ? "" : ", ", seat["name"].asString(), " (", team["name"].asString(), ")");
      }
    }
    return names;
  };

  const bool connected = until(20, [&] { return frame["connected"] == base::Json(true); });
  test::ok(connected, base::cat("connected to ", url));
  if (!connected) return;
  say(base::cat("connected to ", url, "; joining room ", code));
  client->send(Frame{{"type", "SetCode"}, {"code", std::string(code)}});
  client->send(Frame{{"type", "JoinRoom"}});
  const bool joined = until(12, [&] { return frame["screen"] == "Room"; });
  test::ok(joined, base::cat("joined the host's room (screen ", base::str(frame["screen"]), ")"));
  if (!joined) return;
  until(1, [] { return false; });
  say(base::cat("in room ", frame["room"]["model"]["code"].asString(), "; humans: ", humans()));
  test::ok(base::includes(humans(), "Guest box"), "the room seats this guest");

  const bool started = until(240, [&] { return frame["screen"] == "Loading" || frame["screen"] == "Match"; });
  test::ok(started, "the host started the match");
  say(base::cat("the host started the match: screen ", base::str(frame["screen"])));
}

}  // namespace cl::client
