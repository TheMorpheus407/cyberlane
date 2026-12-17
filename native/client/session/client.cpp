// The client behind the seam, without a browser: the reference of native/client/session/client (Client::create).
// `send(intent)` any number of times, then `advance(seconds)` for the frame, as native/client/view/client.h says.
// Everything is a function of what is handed in: the transport's events, the intents and the seconds. The clock is
// the sum of the seconds; nothing reads the machine's time (clientNow() below is what the three translated files
// that call performance.now() get).
#include "client/session/client.h"

#include "sim/types.h"

namespace cl::client {

static base::Cell<double> clock();

static base::Cell<double> clock() {
  static thread_local const base::Cell<double> value(0);
  return value;
}

/** The client's clock in milliseconds: the time of the frame being built. */
double clientNow() {
  return clock().get();
}

HeadlessClient::HeadlessClient(base::Ref<ClientOptions> opts)
    : net(base::create<Connection>(opts->serverUrl, opts->transport, opts->store)), session(base::create<Session>(net, opts->store, opts->lan)) {
  if (opts->name.has() && !(*opts->name).empty()) session->name = *opts->name;
}

/** Something the player did; it takes effect in the next advance(). */
void HeadlessClient::send(PlayerIntent intent) {
  intents.push(intent);
}

/** Steps the client by `seconds` of real time and returns the frame to draw. */
base::Record<base::Json> HeadlessClient::advance(double seconds) {
  now += seconds * 1000;
  clock().set(now);
  if (!started) {
    started = true;
    const auto name = base::trim(session->name);
    net->connect(name.empty() ? "Player" : name, now);
  }
  for (const auto& msg : net->poll(now)) {
    // What arrives is unchecked. A message this client does not know or cannot read (a `t` added later, a field that
    // is missing or of another type) is passed over whole, where the source passes over an unknown `t` and goes on
    // with `undefined` for a missing field; it must not end the frame.
    base::Opt<protocol::ServerMessage> typed = base::none;
    try {
      typed = base::castJson<protocol::ServerMessage>(msg);
    } catch (const base::Error& e) {
      continue;
    }
    session->onMessage(*typed, now);
  }
  for (const auto& i : intents.splice(0)) session->intent(i, now);
  return session->frame(now, seconds);
}

/** The messages handed to the transport since the last call (the oracle's "commands out"). */
base::Array<protocol::ClientMessage> HeadlessClient::takeSent() {
  const auto out = net->sent.slice(sentBefore);
  sentBefore = net->sent.length();
  return out;
}

}  // namespace cl::client
