// The connection to the match server, without a browser: the reference of native/client/session/connection.
//
// What packages/client/src/net.ts does, with three things turned inside out so that nothing here waits or is
// called back: the socket is a Transport that is polled, timers are times compared with the clock the caller
// hands in, and the session token is kept by a Store (a file in the user directory) instead of sessionStorage.
// Every number is net.ts's: first retry after 400 ms, doubling up to 5000 ms; a ping every 2000 ms; close code
// 4001 means the account signed out or connected elsewhere, and the connection is then not retried by itself.
#include "client/session/connection.h"
#include "protocol/codec.h"
#include "protocol/messages.h"
#include "sim/systems/commands.h"

namespace cl::client {

const std::string TOKEN_KEY = "cyberlane.token";
constexpr double RETRY_FIRST_MS = 400;
constexpr double RETRY_MAX_MS = 5000;
constexpr double PING_MS = 2000;
/** The server's close code for "the account signed out or connected from somewhere else". */
constexpr double CLOSE_DISPLACED = 4001;

Connection::Connection(std::string url, base::Ref<Transport> transport, base::Ref<Store> store, base::Fn<base::Null<std::string>()> ticket)
    : url(url), transport(transport), store(store), tokenKey(TOKEN_KEY), ticket(ticket) {
  this->retryMs = RETRY_FIRST_MS;
  this->token = base::toJson(store->get(TOKEN_KEY));
}

void Connection::retarget(std::string url, std::string tokenKey) {
  this->close();
  this->url = url;
  this->tokenKey = tokenKey.empty() ? TOKEN_KEY : tokenKey;
  this->token = base::toJson(this->store->get(this->tokenKey));
  this->retryMs = RETRY_FIRST_MS;
  this->retryAt = base::none;
  this->displaced = false;
  this->failures = 0;
  this->lastFailure = "";
  this->serverName = "";
}

void Connection::connect(std::string name, double now) {
  this->name = name;
  this->stopped = false;
  this->displaced = false;
  if (this->socket && this->socketOpen) {
    // A guest renames with a second hello. An account's name is the server's; there is nothing to say.
    if (this->helloSent && !this->account)
      this->send(base::make<protocol::ClientMessageHello>(
          {.v = protocol::PROTOCOL_VERSION,
           .name = name,
           .token = this->token.isString() && this->token.truthy() ? base::Opt<std::string>(this->token.asString()) : base::none}));
    return;
  }
  if (this->socket) return;  // still connecting: the hello that follows carries the new name
  this->open(now);
}

/** Closes the connection, if there is one, and opens a new one at once (a new hello, with or without a ticket). */
void Connection::reconnect(double now) {
  this->stopped = false;
  this->displaced = false;
  if (this->socket) {
    this->transport->close();
    this->closed();
  }
  this->open(now);
}

/** The sign-in state changed: if the connection says otherwise, it is opened again with a hello that fits. */
void Connection::syncAccount(bool signedIn, double now) {
  if (this->socket && !this->helloSent) return;
  if (!this->socket || this->displaced || this->sentTicket != signedIn) this->reconnect(now);
}

/**
 * Takes what arrived, keeps the connection alive, and returns the server's messages in order. `foreground` is
 * false while the game's window is hidden: no pings then (net.ts, visibilitychange).
 */
base::Array<base::Json> Connection::poll(double now, bool foreground) {
  const base::Array<base::Json> out = {};
  if (!this->socket && !this->stopped && this->retryAt.has() && now >= *this->retryAt) this->open(now);
  for (const auto& ev : this->transport->poll()) {
    if (!this->socket) continue;
    if (ev.is<TransportEventOpen>()) {
      this->socketOpen = true;
      this->retryMs = RETRY_FIRST_MS;
      this->status = NetStatus::open;
      this->failures = 0;
      this->lastFailure = "";
      this->hello();
      this->nextPingAt = now + PING_MS;
    } else if (const auto evMessage = ev.tryAs<TransportEventMessage>()) {
      const auto msg = protocol::decodeServerMessage(evMessage->text);
      if (!msg.has()) continue;
      if ((*msg)["t"] == "view") this->countView(base::length(evMessage->text), (*msg)["key"].truthy());
      if ((*msg)["t"] == "welcome") {
        // A welcome whose token is no text leaves the token as it was (the source would store and send back whatever came).
        if ((*msg)["token"].isString()) {
          this->token = (*msg)["token"];
          this->store->set(this->tokenKey, (*msg)["token"].asString());
        }
        this->welcomed = true;
        this->account = (*msg)["account"] == true;
        this->serverName = (*msg)["name"];
      }
      if ((*msg)["t"] == "pong")
        this->stats->rttMs = now - ((*msg)["c"].isNumber() ? (*msg)["c"].asNumber()
                                    : (*msg)["c"].isNull() ? 0
                                    : (*msg)["c"].isBool() ? double((*msg)["c"].asBool())
                                                           : base::toNumber(base::str((*msg)["c"])));
      if ((*msg)["t"] == "error" && (*msg)["code"] == "version") this->stopped = true;
      out.push(*msg);
    } else {
      if (!this->socketOpen) {
        this->failures++;
        this->lastFailure = ev.as<TransportEventClose>()->why;
      }
      if (ev.as<TransportEventClose>()->code == CLOSE_DISPLACED) {
        this->stopped = true;
        this->displaced = true;
      }
      this->closed();
      if (this->stopped) continue;
      this->retryAt = now + this->retryMs;
      this->retryMs = base::min(RETRY_MAX_MS, this->retryMs * 2);
    }
  }
  if (this->socketOpen && foreground && this->nextPingAt.has() && now >= *this->nextPingAt) {
    this->send(base::make<protocol::ClientMessagePing>({.c = now}));
    this->nextPingAt = now + PING_MS;
  }
  return out;
}

void Connection::send(protocol::ClientMessage msg) {
  if (!this->socket || !this->socketOpen) return;
  // Whatever is sent before the hello follows it, in order.
  if (!this->helloSent)
    this->waiting.push(msg);
  else
    this->write(msg);
}

/** Sends a command and returns its number, which the server's acknowledgement echoes. */
double Connection::command(sim::Command cmd) {
  const double n = this->nextCommand++;
  this->send(base::make<protocol::ClientMessageCmd>({.n = n, .cmd = cmd}));
  return n;
}

/** A command number for a command that is sent later (commandAs); the server only echoes numbers. */
double Connection::reserve() {
  return this->nextCommand++;
}

void Connection::commandAs(double n, sim::Command cmd) {
  this->send(base::make<protocol::ClientMessageCmd>({.n = n, .cmd = cmd}));
}

void Connection::close() {
  this->stopped = true;
  if (this->socket) {
    this->transport->close();
    this->closed();
  }
}

void Connection::write(protocol::ClientMessage msg) {
  this->sent.push(msg);
  this->transport->send(protocol::encodeMessage(base::make<protocol::ClientMessage>(msg)));
}

/** The first message of a connection: with an account's fresh one-time ticket, otherwise a guest's hello. */
void Connection::hello() {
  const auto ticket = this->ticket();
  this->sentTicket = ticket.has();
  this->write(base::make<protocol::ClientMessageHello>(
      {.v = protocol::PROTOCOL_VERSION,
       .name = this->name,
       .token = this->token.isString() && this->token.truthy() ? base::Opt<std::string>(this->token.asString()) : base::none,
       .ticket = ticket}));
  this->helloSent = true;
  for (const auto& msg : this->waiting.splice(0)) this->write(msg);
}

void Connection::closed() {
  this->nextPingAt = base::none;
  this->socket = false;
  this->socketOpen = false;
  this->helloSent = false;
  this->account = false;
  this->welcomed = false;
  this->waiting.setLength(0);
  this->status = NetStatus::closed;
}

void Connection::open(double now) {
  (void)now;
  this->status = NetStatus::connecting;
  this->retryAt = base::none;
  this->socket = true;
  this->socketOpen = false;
  this->transport->open(this->url);
}

void Connection::countView(double bytes, bool key) {
  const auto s = this->stats;
  s->viewMessages++;
  s->viewBytes += bytes;
  if (key) {
    s->keyMessages++;
    s->keyBytes += bytes;
  }
  if (bytes > s->maxViewBytes) s->maxViewBytes = bytes;
  s->recent.push(bytes);
  if (s->recent.length() > 100) s->recent.shift();
}

}  // namespace cl::client
