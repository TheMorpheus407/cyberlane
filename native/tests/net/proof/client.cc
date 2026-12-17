// The client end of native/net against the TypeScript match server (packages/server/src/main.ts): a guest says hello,
// opens a room, starts the match, reads views until the match has run a while, measures a round trip, sends a
// malformed and an oversized frame, leaves and closes. Every frame is JSON text as the protocol wants it; this
// program parses with base::Json and checks the envelope only (the messages' types are native/protocol's, written in a
// later wave).
//
// usage: proof_client <ws url> <protocol version> <mode> <map> <views to read>
// Prints one line per step and a last line "proof_client: ok" or "proof_client: FAILED <why>"; exit code 0 or 1.
#include <cstdio>
#include <string>

#include "base/base.h"
#include "net/loop.h"
#include "net/websocket.h"

using namespace cl;

namespace {

struct Session {
  base::Ref<net::WebSocket> ws;
  base::Array<base::Json> received{};
  bool opened = false;
  bool closed = false;
  double closeCode = 0;
  std::string error;
  double bytes = 0;
  double largest = 0;
};

[[noreturn]] void failed(const std::string& why) {
  std::printf("proof_client: FAILED %s\n", why.c_str());
  std::fflush(stdout);
  std::exit(1);
}

double count(Session& s, const std::string& type) {
  double n = 0;
  for (const auto& m : s.received) {
    if (m["t"].isString() && m["t"].asString() == type) n++;
  }
  return n;
}

base::Json last(Session& s, const std::string& type) {
  for (double i = s.received.length() - 1; i >= 0; i--) {
    if (s.received[i]["t"].isString() && s.received[i]["t"].asString() == type) return s.received[i];
  }
  return base::Json();
}

void waitFor(Session& s, const std::string& type, double n, double ms) {
  if (!net::runUntil([&] { return count(s, type) >= n || s.closed; }, ms)) failed("no " + type + " within " + base::str(ms) + " ms");
  if (count(s, type) < n) failed("closed (" + base::str(s.closeCode) + ") before " + type + ": " + s.error);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 6) {
    std::fprintf(stderr, "usage: proof_client <ws url> <protocol version> <mode> <map> <views>\n");
    return 2;
  }
  const std::string url = argv[1];
  const double version = std::stod(argv[2]);
  const std::string mode = argv[3];
  const std::string map = argv[4];
  const double views = std::stod(argv[5]);

  Session s;
  s.ws = net::connect(url);
  s.ws->onOpen([&] { s.opened = true; });
  s.ws->onMessage([&](std::string data, bool isBinary) {
    if (isBinary) failed("a binary frame from the server");
    s.bytes += static_cast<double>(data.size());
    if (static_cast<double>(data.size()) > s.largest) s.largest = static_cast<double>(data.size());
    s.received.push(base::Json::parse(data));
  });
  s.ws->onError([&](std::string message) { s.error = message; });
  s.ws->onClose([&](double code, std::string /*reason*/) {
    s.closed = true;
    s.closeCode = code;
  });
  if (!net::runUntil([&] { return s.opened || s.closed; }, 10000) || !s.opened) failed("no connection: " + s.error);
  std::printf("open: %s\n", url.c_str());

  s.ws->send(base::cat("{\"t\":\"hello\",\"v\":", version, ",\"name\":\"Björn​ C++\"}"));
  waitFor(s, "welcome", 1, 5000);
  const base::Json welcome = last(s, "welcome");
  std::printf("welcome: name %s, %d modes, token of %d characters\n", welcome["name"].asString().c_str(),
              static_cast<int>(welcome["modes"].asArray().length()), static_cast<int>(welcome["token"].asString().size()));

  s.ws->send("{\"t\":\"create\",\"mode\":\"" + mode + "\",\"map\":\"" + map + "\"}");
  waitFor(s, "room", 1, 5000);
  std::printf("room: %s\n", last(s, "room")["room"]["code"].asString().c_str());

  s.ws->send("{\"t\":\"start\"}");
  waitFor(s, "start", 1, 10000);
  std::printf("start: map %s, seat %s\n",
              last(s, "start")["match"]["map"]["id"].isString() ? last(s, "start")["match"]["map"]["id"].asString().c_str() : "?",
              base::str(last(s, "start")["match"]["seat"]).c_str());
  // Protocol 9: the clock starts when every human said ready.
  if (version >= 9) s.ws->send("{\"t\":\"ready\"}");
  waitFor(s, "view", views, 60000);
  std::printf("views: %d, %d bytes received, largest frame %d bytes\n", static_cast<int>(count(s, "view")), static_cast<int>(s.bytes),
              static_cast<int>(s.largest));

  const double t0 = net::now();
  s.ws->send("{\"t\":\"ping\",\"c\":7}");
  waitFor(s, "pong", 1, 5000);
  std::printf("pong: c %s at tick %s after %.1f ms\n", base::str(last(s, "pong")["c"]).c_str(), base::str(last(s, "pong")["tick"]).c_str(),
              net::now() - t0);

  s.ws->send("{not json");
  waitFor(s, "error", 1, 5000);
  std::printf("error: %s\n", last(s, "error")["code"].asString().c_str());
  s.ws->send(std::string(50 * 1024, ' '));
  waitFor(s, "error", 2, 5000);
  std::printf("error: %s\n", last(s, "error")["code"].asString().c_str());

  s.ws->send("{\"t\":\"leave\"}");
  waitFor(s, "lobby", 1, 5000);
  std::printf("lobby\n");
  s.ws->close(1000, "done");
  if (!net::runUntil([&] { return s.closed; }, 5000)) failed("the close was not answered");
  std::printf("closed: %d\n", static_cast<int>(s.closeCode));
  if (s.closeCode != 1000) failed("closed with " + base::str(s.closeCode));
  std::printf("proof_client: ok\n");
  return 0;
}
