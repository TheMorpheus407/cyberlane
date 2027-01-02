// What the menu does when the connection to the own match server breaks, against the native server over a real socket:
// while a quick match is being set up (the room must stay usable), and in a running match (a short interruption goes
// on, a server that is gone ends the match with a message and the menu).
#include "base/test.h"
#include "client/seam/netTransport.h"
#include "client/session/client.h"
#include "net/loop.h"
#include "server/server.h"

namespace cl::client {

namespace {

using Frame = base::Record<base::Json>;

/** The client's socket with a wire that can be cut: the client hears of it as of any lost connection. */
class CutTransport : public Transport {
 public:
  void open(std::string url) override { inner->open(url); }
  void close() override { inner->close(); }
  void send(std::string text) override {
    if (cutAtStart && base::indexOf(text, "\"t\":\"start\"") >= 0) {
      cutAtStart = false;
      cut();
      return;
    }
    inner->send(text);
  }
  base::Array<TransportEvent> poll() override {
    if (!lost) return inner->poll();
    lost = false;
    return {TransportEvent(base::make<TransportEventClose>({.code = 1006}))};
  }
  void cut() {
    inner->close();
    lost = true;
  }

  /** The connection breaks before the next Start gets out. */
  bool cutAtStart = false;

 private:
  bool lost = false;
  const base::Ref<Transport> inner = createNetTransport();
};

base::Ref<server::RunningServer> quietServer(double port = 0) {
  const auto options = base::make<server::ServerOptions>({});
  options->port = port;
  options->seed = 7;
  options->logDir = base::Opt<base::Null<std::string>>(base::Null<std::string>(base::none));
  options->loading = base::make<server::LoadingTimesPatch>({.countdownMs = 300});
  options->log = base::Fn<void(std::string)>([](std::string /*line*/) {});
  return server::startServer(options);
}

struct Player {
  base::Ref<CutTransport> wire = base::create<CutTransport>();
  base::Ref<HeadlessClient> client;
  Frame frame;
  double starts = 0;

  explicit Player(std::string url)
      : client(base::create<HeadlessClient>(base::make<ClientOptions>({.serverUrl = url, .transport = wire, .store = createMemoryStore()}))) {}

  void send(std::string type) { client->send(PlayerIntent{{"type", type}}); }

  std::string screen() const { return frame["screen"].asString(); }

  /** Frames of a sixtieth of a second until `done`, at most `seconds`. */
  bool until(double seconds, const std::function<bool()>& done) {
    for (double i = 0; i < seconds * 60; i++) {
      net::runFor(1000.0 / 60);
      frame = client->advance(1.0 / 60);
      for (const auto& msg : client->takeSent())
        if (msg.is<protocol::ClientMessageStart>()) starts++;
      if (screen() == "Loading")
        client->send(PlayerIntent{{"type", "LoadingProgress"},
                                  {"modelsDone", 1},
                                  {"modelsTotal", 1},
                                  {"soundsDone", 1},
                                  {"soundsTotal", 1},
                                  {"built", 1},
                                  {"warm", 1},
                                  {"settled", true},
                                  {"ready", true}});
      if (done()) return true;
    }
    return false;
  }

  bool reaches(std::string name, double seconds = 20) {
    return until(seconds, [&] { return screen() == name; });
  }

  std::string error() const { return client->session->status; }
};

void close(base::Ref<server::RunningServer> server) {
  server->close();
  net::runFor(50);
}

const char* const STOPPED = "match server on this computer stopped";

}  // namespace

CL_TEST("quick play: starts its room exactly once") {
  const auto server = quietServer();
  Player p(server->wsUrl);
  test::ok(p.reaches("Home"));
  p.send("QuickPlay");
  p.send("QuickPlay");
  test::ok(p.reaches("Match"), p.screen());
  test::equal(p.starts, 1);
  close(server);
}

CL_TEST("quick play: a connection lost between the room and its start leaves a room that works") {
  const auto server = quietServer();
  Player p(server->wsUrl);
  test::ok(p.reaches("Home"));
  p.wire->cutAtStart = true;
  p.send("QuickPlay");
  test::ok(p.until(10, [&] { return p.client->session->room.has() && p.client->net->status != NetStatus::open; }),
           "the room is there, then the wire is cut");
  const std::string code = (*p.client->session->room)->code;
  test::ok(p.reaches("Room"), base::cat("after the reconnect the room is shown, not ", p.screen()));
  test::equal((*p.client->session->room)->code, code, "the same room");
  p.send("RoomLeave");
  test::ok(p.reaches("Home"));
  const double before = p.starts;
  p.send("QuickPlay");
  test::ok(p.reaches("Match"), p.screen());
  test::equal(p.starts - before, 1);
  close(server);
}

CL_TEST("quick play: asked for while there is no connection, it can be asked for again") {
  const auto server = quietServer();
  Player p(server->wsUrl);
  test::ok(p.reaches("Home"));
  p.wire->cut();
  p.until(0.05, [] { return false; });
  p.send("QuickPlay");
  test::ok(p.until(10, [&] { return p.client->net->welcomed; }), "connected again");
  test::equal(p.screen(), "Home");
  p.send("QuickPlay");
  test::ok(p.reaches("Match"), p.screen());
  close(server);
}

CL_TEST("a running match goes on after a short interruption") {
  const auto server = quietServer();
  Player p(server->wsUrl);
  test::ok(p.reaches("Home"));
  p.send("QuickPlay");
  test::ok(p.reaches("Match"));
  p.wire->cut();
  test::ok(p.until(5, [&] { return p.client->net->status != NetStatus::open; }), "the wire is cut");
  test::equal(p.screen(), "Match", "the match stays on the screen");
  test::ok(p.until(5, [&] { return p.client->net->welcomed; }), "connected again");
  const double tick = p.frame["serverTick"].asNumber();
  test::ok(p.until(10, [&] { return p.screen() == "Match" && p.frame["serverTick"].asNumber() > tick + 60; }), "the server's clock goes on");
  test::equal(p.error(), "");
  close(server);
}

CL_TEST("a running match whose server stops ends in the menu, which says why") {
  const auto server = quietServer();
  const double port = server->port;
  Player p(server->wsUrl);
  test::ok(p.reaches("Home"));
  p.send("QuickPlay");
  test::ok(p.reaches("Match"));
  close(server);
  test::ok(p.reaches("Home", 15), base::cat("back in the menu, not on ", p.screen()));
  test::match(p.error(), STOPPED);
  test::equal(p.frame["home"]["error"].asString(), p.error(), "the menu shows it");
  test::equal(p.client->session->room.has(), false);

  // The server is there again: Play works from the same menu.
  const auto again = quietServer(port);
  test::ok(p.until(15, [&] { return p.client->net->welcomed; }), "connected to the new server");
  p.send("QuickPlay");
  test::ok(p.reaches("Match"), p.screen());
  close(again);
}

CL_TEST("a match left while its server is gone ends in the menu too, not in the room of that server") {
  const auto server = quietServer();
  Player p(server->wsUrl);
  test::ok(p.reaches("Home"));
  p.send("QuickPlay");
  test::ok(p.reaches("Match"));
  // Cut first: as with a server that crashed, no word about the room arrives any more.
  p.wire->cut();
  close(server);
  test::ok(p.until(0.1, [&] { return p.client->net->status != NetStatus::open; }), "the wire is cut");
  p.send("LeaveMatch");
  p.until(0.05, [] { return false; });
  test::equal(p.screen(), "Room", "left before the loss was certain");
  test::ok(p.reaches("Home", 15), base::cat("back in the menu, not on ", p.screen()));
  test::match(p.error(), STOPPED);
  test::equal(p.client->session->room.has(), false);
}

CL_TEST("a server started again at once does not know the match: the menu says so") {
  const auto server = quietServer();
  const double port = server->port;
  Player p(server->wsUrl);
  test::ok(p.reaches("Home"));
  p.send("QuickPlay");
  test::ok(p.reaches("Match"));
  // Back before the first retry (400 ms), so no connection is ever refused.
  close(server);
  const auto again = quietServer(port);
  test::ok(p.reaches("Home", 15), base::cat("back in the menu, not on ", p.screen()));
  test::match(p.error(), STOPPED);
  close(again);
}

}  // namespace cl::client
