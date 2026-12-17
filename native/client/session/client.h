// The client behind the seam, without a browser: the reference of native/client/session/client (Client::create).
// `send(intent)` any number of times, then `advance(seconds)` for the frame, as native/client/view/client.h says.
// Everything is a function of what is handed in: the transport's events, the intents and the seconds. The clock is
// the sum of the seconds; nothing reads the machine's time (clientNow() below is what the three translated files
// that call performance.now() get).
#pragma once

#include <string>

#include "base/base.h"
#include "client/match/match.h"
#include "client/session/connection.h"
#include "client/session/session.h"
#include "protocol/messages.h"

namespace cl::client {

/** The client's clock in milliseconds: the time of the frame being built. */
double clientNow();

struct ClientOptions {
  std::string serverUrl;
  base::Ref<Transport> transport;
  base::Ref<Store> store;
  base::Opt<std::string> name = base::none;
  /** What a game in the local network needs (session/lan.h); absent: joining only, on the usual port. */
  base::Opt<base::Ref<LanOptions>> lan = base::none;
};
CL_FIELDS(ClientOptions, serverUrl, transport, store, name, lan);

class HeadlessClient {
 public:
  const base::Ref<Connection> net;
  const base::Ref<Session> session;

 private:
  double now = 0;
  bool started = false;
  const base::Array<PlayerIntent> intents = {};
  double sentBefore = 0;

 public:
  explicit HeadlessClient(base::Ref<ClientOptions> opts);

  /** Something the player did; it takes effect in the next advance(). */
  void send(PlayerIntent intent);

  /** Steps the client by `seconds` of real time and returns the frame to draw. */
  base::Record<base::Json> advance(double seconds);

  /** The messages handed to the transport since the last call (the oracle's "commands out"). */
  base::Array<protocol::ClientMessage> takeSent();
};

}  // namespace cl::client
