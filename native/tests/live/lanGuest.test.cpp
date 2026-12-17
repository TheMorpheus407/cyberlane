// A guest of a game in the local network on a machine that cannot draw the game: the client's logic alone (the
// library the game links), over the real network, with its frames as the proof. It listens for a hosted game, joins
// the first it hears by the address the announcement came from, sits in the host's room and stays until the host
// ends the game; every step is a line of its output.
//
// It runs only where it is asked to: CL_LAN_GUEST=<port> names the port games are announced on (the host's
// CYBERLANE_LAN_PORT). Without it the test passes and does nothing (the build machine's test run hosts no game).
//
//     CL_CONTENT=<content> CL_LAN_GUEST=1750 t.live.lanGuest
#include <cstdlib>

#include "base/test.h"
#include "client/seam/netTransport.h"
#include "client/session/client.h"
#include "net/loop.h"

namespace cl::client {

CL_TEST("lan: a guest on another machine hears the hosted game, joins it and is sent home when the host ends it") {
  const char* asked = std::getenv("CL_LAN_GUEST");  // NOLINT(concurrency-mt-unsafe)
  if (asked == nullptr || std::string(asked).empty()) {
    test::ok(true, "not asked for (CL_LAN_GUEST names the port)");
    return;
  }
  const double port = base::toNumber(asked);
  using Frame = base::Record<base::Json>;
  const auto say = [](std::string line) {
    base::consoleLog(base::cat("guest: ", line));
  };
  // No server of its own: this machine has no game. The client stays offline until it joins.
  const auto lan = base::make<LanOptions>({.serverProgram = "", .logDir = ".", .port = port});
  const auto client = base::create<HeadlessClient>(
      base::make<ClientOptions>({.serverUrl = "", .transport = createNetTransport(), .store = createMemoryStore(), .name = "Guest box", .lan = lan}));
  Frame frame;
  const auto until = [&](double seconds, const std::function<bool()>& done) {
    for (double i = 0; i < seconds * 60; i++) {
      net::runFor(1000.0 / 60);
      frame = client->advance(1.0 / 60);
      if (done()) return true;
    }
    return false;
  };
  const auto lanPart = [&](const char* key) -> base::Json {
    return frame.get("lan").orElse(base::Json(Frame{}))[key];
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

  say(base::cat("listening for games announced on UDP port ", port));
  const bool heard = until(90, [&] { return lanPart("games").isArray() && lanPart("games").asArray().length() > 0; });
  test::ok(heard, "a hosted game was heard in the network");
  if (!heard) return;
  const base::Json game = lanPart("games")[0];
  say(base::cat("heard: \"", game["name"].asString(), "\" at ", game["address"].asString(), " (", game["line"].asString(), ")"));

  client->send(Frame{{"type", "LanJoin"}, {"address", game["address"]}});
  const bool joined = until(12, [&] { return lanPart("state") == "Joined" && frame["screen"] == "Room"; });
  test::ok(joined, base::cat("joined the host's room (", base::str(lanPart("state")), ", ", base::str(lanPart("error")), ")"));
  if (!joined) return;
  until(1, [] { return false; });
  say(base::cat("in the room of ", frame["room"]["model"]["context"].asString(), " at ", lanPart("hostAddress").asString(), "; humans: ", humans()));
  test::ok(base::includes(humans(), "Guest box"), "the room seats this guest");

  const bool ended = until(240, [&] { return lanPart("state") == "Off"; });
  test::ok(ended, "the game in the network ended");
  say(base::cat("back at ", frame["screen"].asString(), "; the menu says: \"", lanPart("notice").asString(), "\""));
  test::equal(lanPart("notice"), "The host ended the game.");
}

}  // namespace cl::client
