// A game in the local network, both sides of native/ over real sockets (client/session/lan.h, server --lan): one
// client hosts (it starts the match server's program, as the game does), a second joins by address, both sit
// in the one room, the host starts the match and both play it; then the host leaves and the guest is told so and is
// back at its own server. And every way a join can fail says so in the player's words.
//
// The server's program is the one built beside the tests (<build>/cyberlane_server). Each client has a server of
// its own in this process (its "home", where the game's bots are), as the launcher gives every game one.
#include <chrono>
#include <filesystem>

#include "base/test.h"
#include "client/seam/netTransport.h"
#include "client/session/client.h"
#include "net/lan.h"
#include "net/loop.h"
#include "net/websocket.h"
#include "server/server.h"

#ifndef _WIN32
#include <unistd.h>
#endif

namespace cl::client {

namespace {

using Frame = base::Record<base::Json>;

base::Ref<server::RunningServer> quietServer(bool singleRoom) {
  const auto options = base::make<server::ServerOptions>({});
  options->port = 0;
  options->seed = 7;
  options->logDir = base::Opt<base::Null<std::string>>(base::Null<std::string>(base::none));
  options->loading = base::make<server::LoadingTimesPatch>({.countdownMs = 1000});
  options->log = base::Fn<void(std::string)>([](std::string /*line*/) {});
  if (singleRoom) options->singleRoom = true;
  return server::startServer(options);
}

/** A port for this run's hosted game: two runs on one machine at the same time do not meet. */
double runPort() {
#ifndef _WIN32
  return 21000 + static_cast<double>(getpid() % 20000);
#else
  return 21777;
#endif
}

std::string serverProgram() {
  std::error_code ec;
  const auto self = std::filesystem::read_symlink("/proc/self/exe", ec);
  if (ec) return "";
  const auto program = self.parent_path().parent_path() / "cyberlane_server";
  return std::filesystem::exists(program) ? program.string() : "";
}

struct Player {
  base::Ref<HeadlessClient> client;
  Frame frame;
  double loaded = 0;
};

Player player(std::string home, std::string name, double port, std::string program = "", base::Ref<Transport> transport = createNetTransport()) {
  const auto lan = base::make<LanOptions>({.serverProgram = program, .logDir = std::filesystem::temp_directory_path().string(), .port = port});
  return Player{base::create<HeadlessClient>(
                    base::make<ClientOptions>({.serverUrl = home, .transport = transport, .store = createMemoryStore(), .name = name, .lan = lan})),
                Frame{}};
}

/** One frame of every player: a sixtieth of a second in which the loop serves this process's servers too. */
void step(std::initializer_list<Player*> players) {
  net::runFor(1000.0 / 60);
  for (Player* p : players) {
    p->frame = p->client->advance(1.0 / 60);
    if (p->frame["screen"] == "Loading") {
      p->loaded = base::min(1.0, p->loaded + 1.0 / 30);
      const double done = base::round(p->loaded * 40);
      p->client->send(Frame{{"type", "LoadingProgress"},
                            {"modelsDone", done},
                            {"modelsTotal", 40},
                            {"soundsDone", done},
                            {"soundsTotal", 40},
                            {"built", p->loaded >= 0.6 ? 1 : 0},
                            {"warm", base::max(0.0, (p->loaded - 0.6) / 0.3)},
                            {"settled", p->loaded >= 1},
                            {"ready", p->loaded >= 1}});
    }
  }
}

bool until(std::initializer_list<Player*> players, double frames, const std::function<bool()>& done) {
  for (double i = 0; i < frames; i++) {
    step(players);
    if (done()) return true;
  }
  return false;
}

std::string screen(const Player& p) {
  return p.frame["screen"].isString() ? p.frame["screen"].asString() : "";
}

std::string lanText(const Player& p, const char* key) {
  const base::Json lan = p.frame.get("lan").orElse(base::Json{});
  return lan.isObject() && lan[key].isString() ? lan[key].asString() : "";
}

double humans(const Player& p) {
  double n = 0;
  const base::Json room = p.frame.get("room").orElse(base::Json{});
  if (!room.isObject()) return 0;
  for (const auto& team : room["model"]["teams"].asArray()) {
    for (const auto& seat : team["seats"].asArray()) {
      if (!base::startsWith(seat["name"].asString(), "Bot · ")) n++;
    }
  }
  return n;
}

/** Where the entity `id` stands in a player's frame; null if the frame does not hold it. */
base::Null<base::Json> place(const Player& p, double id) {
  if (!p.frame.has("entities")) return base::none;
  for (const auto& e : p.frame["entities"].asArray()) {
    if (e["id"].asNumber() == id) return e["pos"];
  }
  return base::none;
}

/**
 * The real socket, except to a url that holds `host`: a connection there is never made and ends as `why` says
 * (TransportEventClose::why: "refused", "unreachable", "timed out"), or with nothing at all for an empty `why`.
 */
class FailingTransport : public Transport {
 public:
  FailingTransport(std::string host, std::string why) : host_(host), why_(why) {}

  void open(std::string url) override {
    away_ = base::includes(url, host_);
    if (!away_) return real_->open(url);
    real_->close();
    if (!why_.empty()) failed_.push(TransportEvent(base::make<TransportEventClose>({.code = net::CLOSE_ABNORMAL, .why = why_})));
  }
  void send(std::string text) override {
    if (!away_) real_->send(text);
  }
  void close() override { real_->close(); }
  base::Array<TransportEvent> poll() override { return away_ ? failed_.splice(0) : real_->poll(); }

 private:
  const base::Ref<Transport> real_ = createNetTransport();
  std::string host_;
  std::string why_;
  bool away_ = false;
  base::Array<TransportEvent> failed_;
};

/** A join that must fail: the text the menu shows. */
std::string failedJoin(std::string home, std::string address, double port, base::Ref<Transport> transport = createNetTransport()) {
  Player p = player(home, "Guest", port, "", transport);
  until({&p}, 240, [&] { return screen(p) == "Home"; });
  p.client->send(Frame{{"type", "LanJoin"}, {"address", address}});
  until({&p}, 60 * 9, [&] { return !lanText(p, "error").empty(); });
  test::equal(lanText(p, "state"), "Off", base::cat("after a failed join of ", address, " the game is in no network game"));
  // And it is back at its own server.
  until({&p}, 240, [&] { return p.frame["connected"] == true; });
  test::ok(p.frame["connected"] == true, base::cat("after a failed join of ", address, " the game is connected to its own server again"));
  return lanText(p, "error");
}

}  // namespace

CL_TEST("lan: a typed address is read, or refused") {
  const auto plain = parseLanAddress("192.168.1.20", 8777);
  test::ok(plain.has(), "an address without a port");
  test::equal((*plain)->url, "ws://192.168.1.20:8777/ws");
  test::equal((*plain)->shown, "192.168.1.20:8777");
  test::equal((*parseLanAddress("  192.168.1.20:9000 ", 8777))->url, "ws://192.168.1.20:9000/ws");
  test::equal((*parseLanAddress("ws://tower.local:8777/ws", 8777))->url, "ws://tower.local:8777/ws");
  test::equal((*parseLanAddress("tower", 8777))->shown, "tower:8777");
  for (const std::string bad :
       {"", "192.168.1", "192.168.1.300", "1.2.3.4:0", "1.2.3.4:99999", "1.2.3.4:", "my pc", "http://x", "a..b", "1.2.3.4:80a"})
    test::ok(!parseLanAddress(bad, 8777).has(), base::cat("\"", bad, "\" is no address"));
}

CL_TEST("lan: a join that cannot work says why") {
  const auto home = quietServer(false);
  const double port = runPort() + 1;
  // Nothing listens on that port of this machine.
  test::match(failedJoin(home->wsUrl, base::cat("127.0.0.1:", port), port), "No game is hosted at 127\\.0\\.0\\.1:");
  // A server that hosts no game for the network: the game's own.
  test::match(failedJoin(home->wsUrl, base::cat("127.0.0.1:", home->port), port), "nobody hosts a game there");
  // What is not an address.
  test::match(failedJoin(home->wsUrl, "my pc", port), "\"my pc\" is not an address");
  // A full room.
  const auto full = base::make<server::ServerOptions>({});
  full->port = 0;
  full->logDir = base::Opt<base::Null<std::string>>(base::Null<std::string>(base::none));
  full->log = base::Fn<void(std::string)>([](std::string /*line*/) {});
  full->singleRoom = true;
  full->limits = base::make<server::LimitsPatch>({.maxMembersPerRoom = 1});
  const auto small = server::startServer(full);
  Player host = player(small->wsUrl, "Host", port);
  until({&host}, 240, [&] { return screen(host) == "Home"; });
  host.client->send(Frame{{"type", "CreateRoom"}});
  until({&host}, 240, [&] { return screen(host) == "Room"; });
  test::match(failedJoin(home->wsUrl, base::cat("127.0.0.1:", small->port), port), "is full");
  small->close();
  home->close();
  net::runFor(50);
}

CL_TEST("lan: a connection that was not made says what the network did") {
  // What a network does with an address nothing answers from depends on the network (user-mode NAT refuses it), so
  // the outcome is handed in. 192.0.2.0/24 is reserved for examples.
  const auto home = quietServer(false);
  const double port = runPort() + 2;
  const std::string at = "192\\.0\\.2\\.77:[0-9]+";
  for (const auto& [why, text] :
       std::initializer_list<std::pair<std::string, std::string>>{{"refused", base::cat("^No game is hosted at ", at, "\\.")},
                                                                  {"unreachable", base::cat("^", at, " cannot be reached from this computer\\.")},
                                                                  {"timed out", base::cat("^No answer from ", at, "\\.")},
                                                                  {"", base::cat("^No answer from ", at, "\\.")}})
    test::match(failedJoin(home->wsUrl, "192.0.2.77", port, base::create<FailingTransport>("192.0.2.77", why)), text,
                base::cat("a connection that ended \"", why, "\""));
  home->close();
  net::runFor(50);
}

CL_TEST("lan: a host who closes his game does not wait for his own connection") {
  const std::string program = serverProgram();
  if (program.empty()) {
    test::ok(true, "the server's program is not built beside the tests; the hosted game is not played here");
    return;
  }
  const double port = runPort() + 1;
  const auto home = quietServer(false);
  Player host = player(home->wsUrl, "Hosting", port, program);
  until({&host}, 240, [&] { return screen(host) == "Home"; });
  // The server gives its clients 300 ms for an answer. The shortest of three, as another program may hold this one up.
  double shortest = base::Infinity;
  for (int round = 0; round < 3 && shortest >= 250; round++) {
    host.client->send(Frame{{"type", "LanHost"}});
    test::ok(until({&host}, 60 * 20, [&] { return screen(host) == "Room" && lanText(host, "state") == "Hosting"; }), lanText(host, "error"));
    host.client->send(Frame{{"type", "LanLeave"}});
    const auto before = std::chrono::steady_clock::now();
    host.frame = host.client->advance(1.0 / 60);
    shortest = base::min(shortest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count());
    test::equal(lanText(host, "state"), "Off");
    test::ok(until({&host}, 240, [&] { return screen(host) == "Home" && host.frame["connected"] == true; }), "back at the own server");
  }
  test::ok(shortest < 250, base::cat("the frame in which the game ends took ", shortest, " ms"));
  home->close();
  net::runFor(50);
}

CL_TEST("lan: a host, a guest, one room, one match; the host leaves") {
  const std::string program = serverProgram();
  if (program.empty()) {
    test::ok(true, "the server's program is not built beside the tests; the hosted game is not played here");
    return;
  }
  const double port = runPort();
  const auto hostHome = quietServer(false);
  const auto guestHome = quietServer(false);
  Player host = player(hostHome->wsUrl, "Hosting", port, program);
  Player guest = player(guestHome->wsUrl, "Joining", port);
  until({&host, &guest}, 240, [&] { return screen(host) == "Home" && screen(guest) == "Home"; });
  test::equal(host.frame["lan"]["available"], true, "the host's game can host");
  test::equal(guest.frame["lan"]["available"], false, "a game without the server's program cannot");

  // ---- Host.
  host.client->send(Frame{{"type", "LanHost"}});
  test::ok(until({&host, &guest}, 60 * 20, [&] { return screen(host) == "Room" && lanText(host, "state") == "Hosting"; }),
           base::cat("the host is in its room (", screen(host), ", ", lanText(host, "state"), ", ", lanText(host, "error"), ")"));
  test::match(lanText(host, "hostAddress"), base::cat("^[0-9.]+:", port, "$"), "the host's screen names the address to join");
  test::match(lanText(host, "hostHint"), "TCP port", "and says which port a firewall has to allow");

  // ---- The guest hears the game in the network (where the machine lets its own broadcasts in), and joins by address.
  const bool heard = until({&host, &guest}, 60 * 4, [&] { return guest.frame["lan"]["games"].asArray().length() > 0; });
  if (heard) {
    const base::Json game = guest.frame["lan"]["games"][0];
    test::equal(game["name"], "Hosting", "the game heard in the network carries its host's name");
    test::match(game["address"].asString(), base::cat(":", port, "$"));
    test::match(game["line"].asString(), "1/[0-9]+ players");
  } else {
    test::ok(true, "this machine does not deliver its own announcements; the list is not checked here");
  }
  guest.client->send(Frame{{"type", "LanAddress"}, {"text", base::cat("127.0.0.1:", port)}});
  guest.client->send(Frame{{"type", "LanJoin"}, {"address", ""}});
  test::ok(until({&host, &guest}, 60 * 8, [&] { return screen(guest) == "Room" && lanText(guest, "state") == "Joined"; }),
           base::cat("the guest is in the host's room (", screen(guest), ", ", lanText(guest, "state"), ", ", lanText(guest, "error"), ")"));
  until({&host, &guest}, 60, [&] { return humans(host) == 2; });
  test::equal(humans(host), 2, "the host sees two humans in the room");
  test::equal(humans(guest), 2, "the guest sees two humans in the room");
  test::equal(guest.frame["room"]["model"]["canConfigure"], false, "the guest does not set the room up");
  test::equal(host.frame["room"]["model"]["canConfigure"], true, "the host does");

  // ---- Both on one team (allies see each other wherever they are), then the match.
  guest.client->send(Frame{{"type", "RoomSeatTake"}, {"id", 1}});
  until({&host, &guest}, 60, [] { return false; });
  host.client->send(Frame{{"type", "RoomStart"}});
  test::ok(until({&host, &guest}, 60 * 40, [&] { return screen(host) == "Match" && screen(guest) == "Match"; }),
           base::cat("both play the match (host ", screen(host), ", guest ", screen(guest), ")"));
  const double guestBody = guest.frame["self"]["entity"].asNumber();
  const double hostBody = host.frame["self"]["entity"].asNumber();
  test::notEqual(guestBody, hostBody, "two Operatives");
  until({&host, &guest}, 60 * 2, [&] { return place(host, guestBody).has() && place(guest, hostBody).has(); });
  const auto guestWas = place(host, guestBody);
  const auto hostWas = place(guest, hostBody);
  test::ok(guestWas.has() && hostWas.has(), "each side's frame holds the other's Operative");
  const auto walk = [](Player& p, double dx, double dy) {
    const base::Json own = *place(p, p.frame["self"]["entity"].asNumber());
    p.client->send(
        Frame{{"type", "MoveTo"}, {"pos", base::Json(Frame{{"x", own["x"].asNumber() + dx}, {"y", own["y"].asNumber() + dy}})}, {"held", false}});
  };
  walk(guest, 6, -4);
  walk(host, 5, 5);
  until({&host, &guest}, 60 * 4, [] { return false; });
  const auto guestNow = place(host, guestBody);
  const auto hostNow = place(guest, hostBody);
  const auto moved = [](const base::Json& a, const base::Json& b) {
    const double dx = a["x"].asNumber() - b["x"].asNumber(), dy = a["y"].asNumber() - b["y"].asNumber();
    return base::sqrt(dx * dx + dy * dy);
  };
  test::ok(guestNow.has() && moved(*guestNow, *guestWas) > 2, "the host saw the guest's Operative walk");
  test::ok(hostNow.has() && moved(*hostNow, *hostWas) > 2, "the guest saw the host's Operative walk");

  // ---- The host leaves: the game ends for both, and each is back at its own server.
  host.client->send(Frame{{"type", "LanLeave"}});
  test::ok(until({&host, &guest}, 60 * 6, [&] { return lanText(guest, "state") == "Off" && screen(guest) == "Home"; }),
           base::cat("the guest is back in its menu (", screen(guest), ", ", lanText(guest, "state"), ")"));
  test::equal(lanText(guest, "notice"), "The host ended the game.");
  test::equal(screen(host), "Home", "the host is back in its menu");
  test::equal(lanText(host, "notice"), "", "and is told nothing: it ended the game itself");
  test::ok(until({&host, &guest}, 60 * 4, [&] { return host.frame["connected"] == true && guest.frame["connected"] == true; }),
           "both are connected to their own servers again");
  test::ok(until({&host, &guest}, 60 * 2, [&] { return hostHome->sessions() >= 1 && guestHome->sessions() >= 1; }), "each at its own");
  // And the guest can play against the bots as before.
  guest.client->send(Frame{{"type", "QuickPlay"}});
  test::ok(until({&host, &guest}, 60 * 10, [&] { return screen(guest) == "Loading" || screen(guest) == "Match"; }),
           "a quick match against the bots starts as before");
  hostHome->close();
  guestHome->close();
  net::runFor(50);
}

}  // namespace cl::client
