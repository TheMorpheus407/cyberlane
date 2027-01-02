// A player's session: survives a dropped connection for a grace period, so that a reconnect with the session
// token lands on the same seat. Rate limiting belongs to the connection (see server.ts), not the session.
#include "server/session.h"

#include "protocol/codec.h"

namespace cl::server {

/** A connection whose send buffer holds more than this is skipped for views until it drains (then a full view). */
constexpr double MAX_BUFFERED_BYTES = 512 * 1024;

void deliver(base::Ref<net::WebSocket> ws, const std::string& text) {
  if (ws->readyState() != net::WebSocket::OPEN) return;
  if (ws->bufferedAmount() > MAX_UNSENT_BYTES) {
    ws->terminate();
    return;
  }
  ws->send(text);
}

Session::Session(std::string token, std::string name) : token(token) {
  this->name = name;
}

bool Session::connected() {
  return this->socket != base::none && this->socket->readyState() == 1;
}

void Session::send(protocol::ServerMessage msg) {
  const auto ws = this->socket;
  if (!ws || ws->readyState() != 1) return;
  deliver(*ws, protocol::encodeMessage(base::create<protocol::ServerMessage>(msg)));
}

/** Sends a window's view, delta-encoded against the last one this connection received. `shared`: the match's. */
void Session::sendView(protocol::Snapshot snapshot, base::Array<sim::ViewEvent> events, base::Ref<protocol::SharedDeltas> shared) {
  const auto ws = this->socket;
  if (!ws || ws->readyState() != 1) {
    this->encoder->reset();
    return;
  }
  if (ws->bufferedAmount() > MAX_BUFFERED_BYTES) {
    // A slow connection misses this view; the next one it gets is complete, so nothing is lost but time.
    this->encoder->reset();
    this->traffic->skippedViews++;
    return;
  }
  const auto msg = this->encoder->message(snapshot, events, shared);
  const auto text = shared->encode(*msg);
  ws->send(text);
  const auto t = this->traffic;
  const double length = base::length(text);
  t->viewMessages++;
  t->viewBytes += length;
  if (msg->key) {
    t->keyMessages++;
    t->keyBytes += length;
  }
  if (length > t->maxViewBytes) t->maxViewBytes = length;
}

}  // namespace cl::server
