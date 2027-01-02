// A scripted WebSocket client for the server tests: records every frame it receives, raw and parsed, and keeps
// the reconstructed view up to date the way the browser client does.
//
// (packages/server/test/helpers.ts on native/net. A received message is kept as it came over the wire, as base::Json:
// `r.msg.t === "pong"` is `r->msg["t"].asString() == "pong"`, `(r.msg as { code: string }).code` is
// `r->msg["code"].asString()`. What the client keeps of it is typed: `room`, `start`, `loading`, `views`. Where the
// TypeScript awaited, the call runs the loop until it is done: `until`, `flush`, `opened`, `connect`, `sleep`.)
#pragma once

#include <string>

#include "base/base.h"
#include "net/websocket.h"
#include "protocol/messages.h"
#include "protocol/snapshot.h"
#include "sim/view/types.h"

namespace cl::server {

struct Received {
  std::string raw;
  base::Json msg;
};
CL_FIELDS(Received, raw, msg);

class TestClient : public base::Self {
 public:
  base::Ref<net::WebSocket> ws;
  base::Array<base::Ref<Received>> received;
  base::Array<base::Ref<sim::PlayerView>> views;
  base::Ref<protocol::ViewDecoder> decoder = base::create<protocol::ViewDecoder>();
  std::string token = "";
  base::Null<base::Ref<protocol::RoomInfo>> room = base::none;
  base::Null<base::Ref<protocol::MatchStart>> start = base::none;
  /** Where the match's start stands (the last `loading` message). */
  base::Null<base::Ref<protocol::MatchLoading>> loading = base::none;
  /** Says `ready` as soon as a match starts, as a client that has nothing to load. */
  bool autoReady = true;
  bool closed = false;
  double closeCode = 0;
  std::string closeReason = "";

  /** `address`: the player's address as a reverse proxy would pass it on (X-Forwarded-For); absent: no proxy. */
  explicit TestClient(std::string url, base::Opt<std::string> address = base::none);
  ~TestClient();
  /** After base::create: the socket's handlers (they need a reference to this client). `connect` calls it. */
  void listen();

  void opened();
  void sendRaw(std::string data, bool binary = false);
  /** `c.send({ t: "seat", seat: 1 })`: the message as JSON. */
  void send(base::Json msg);
  /** Sends a command and returns the number it was sent under. */
  double cmd(base::Json cmd);
  /** Returns when `pred` holds for the client's state, or fails after `ms`. */
  void until(base::Fn<bool()> pred, double ms = 10000, std::string what = "condition");
  /** Commands sent with `cmd`, and those the server has answered (an ack, or an error naming the command). */
  double sentCommands();
  double answeredCommands();
  /**
   * A round trip: returns the server's match tick once the pong is back, so everything the server sent before it has
   * arrived too.
   */
  double flush(double ms = 30000);
  /** The last message of a type, or undefined (`.isUndefined()`). */
  base::Json last(std::string t);
  double count(std::string t);
  base::Array<std::string> errors();
  base::Opt<base::Ref<sim::PlayerView>> view();
  void close();

 private:
  double n = 0;
  double pings = 0;
};

/** `ready` false: the client does not say `ready` by itself when a match starts (the loading tests do). */
base::Ref<TestClient> connect(std::string url, std::string name = "Tester", base::Opt<std::string> token = base::none, bool ready = true,
                              base::Opt<std::string> address = base::none);

/** `await sleep(ms)`: the loop runs for that long. */
void sleep(double ms);

/** `{ t: "hello", v: 9 }` written in a test: an object of JSON from pairs. */
base::Json json(std::initializer_list<std::pair<std::string, base::Json>> members);

}  // namespace cl::server
