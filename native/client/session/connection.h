// The connection to the match server, without a browser: the reference of native/client/session/connection.
//
// What packages/client/src/net.ts does, with three things turned inside out so that nothing here waits or is
// called back: the socket is a Transport that is polled, timers are times compared with the clock the caller
// hands in, and the session token is kept by a Store (a file in the user directory) instead of sessionStorage.
// Every number is net.ts's: first retry after 400 ms, doubling up to 5000 ms; a ping every 2000 ms; close code
// 4001 means the account signed out or connected elsewhere, and the connection is then not retried by itself.
#pragma once

#include <string>

#include "base/base.h"
#include "protocol/messages.h"
#include "sim/systems/commands.h"

namespace cl::client {

CL_ENUM(TransportEventTag, open, message, close);

struct TransportEventOpen {
  TransportEventTag kind = TransportEventTag::open;
};
CL_FIELDS(TransportEventOpen, kind);
CL_TAG(TransportEventOpen, kind);

struct TransportEventMessage {
  TransportEventTag kind = TransportEventTag::message;
  std::string text;
};
CL_FIELDS(TransportEventMessage, kind, text);
CL_TAG(TransportEventMessage, kind);

struct TransportEventClose {
  TransportEventTag kind = TransportEventTag::close;
  double code;
  /**
   * Why a connection was never made, if the socket said so: "refused" (the machine answered, nothing listens there),
   * "unreachable", "timed out", "unknown host". Empty for a connection that was open, and where nothing is known.
   */
  std::string why = "";
};
CL_FIELDS(TransportEventClose, kind, code, why);
CL_TAG(TransportEventClose, kind);

/** What a socket did since it was last asked (native/net: `poll`). */
using TransportEvent = base::Union<TransportEventOpen, TransportEventMessage, TransportEventClose>;

/** One WebSocket at a time, never blocking (the assumption about native/net). */
class Transport {
 public:
  virtual ~Transport() = default;
  /** Starts connecting; an earlier socket is dropped without a close event. */
  virtual void open(std::string url) = 0;
  virtual void send(std::string text) = 0;
  /** Closes the socket; no close event follows. */
  virtual void close() = 0;
  /** Everything that happened since the last call, in order. */
  virtual base::Array<TransportEvent> poll() = 0;
};

/** Small values that outlive the process (the user directory). */
class Store {
 public:
  virtual ~Store() = default;
  virtual base::Null<std::string> get(std::string key) = 0;
  virtual void set(std::string key, std::string value) = 0;
};

struct NetStats {
  double viewMessages;
  double viewBytes;
  double keyBytes;
  double keyMessages;
  double maxViewBytes;
  /** Size of the last 100 view messages, for a rolling average. */
  base::Array<double> recent;
  double rttMs;
};
CL_FIELDS(NetStats, viewMessages, viewBytes, keyBytes, keyMessages, maxViewBytes, recent, rttMs);

CL_ENUM(NetStatus, connecting, open, closed);

class Connection {
 public:
  NetStatus status = NetStatus::closed;
  base::Json token;
  std::string name = "";
  /** True once the server welcomed this connection as an account's; the name shown is then the account's. */
  bool account = false;
  /** The name the server knows this connection by (an account's name, or the guest's own). */
  base::Json serverName = "";
  /** Closed with 4001: not retried by itself; `reconnect()` or `syncAccount()` opens it again. */
  bool displaced = false;
  const base::Ref<NetStats> stats =
      base::make<NetStats>({.viewMessages = 0, .viewBytes = 0, .keyBytes = 0, .keyMessages = 0, .maxViewBytes = 0, .recent = {}, .rttMs = 0});
  /** The server this connection goes to; `retarget` changes it. */
  std::string url;
  /**
   * Since the last `retarget` or the last open connection: how many attempts ended without one, and what the last of
   * them said (TransportEventClose::why). A game in the local network reads them to say why a host cannot be reached.
   */
  double failures = 0;
  std::string lastFailure = "";
  /** True once the server of this target welcomed this connection; false again when it closed. */
  bool welcomed = false;
  /** Every message handed to the transport, in order (the oracle compares them). */
  const base::Array<protocol::ClientMessage> sent = {};

 private:
  const base::Ref<Transport> transport;
  const base::Ref<Store> store;
  /** The store's key of the session token for this target (a server knows only the tokens it gave out). */
  std::string tokenKey;
  /** The ticket of the signed-in account for the next hello, or null for a guest (session/account asks for it). */
  const base::Fn<base::Null<std::string>()> ticket;
  bool socket = false;
  bool socketOpen = false;
  double retryMs;
  base::Null<double> retryAt = base::none;
  bool stopped = true;
  double nextCommand = 0;
  base::Null<double> nextPingAt = base::none;
  bool helloSent = false;
  bool sentTicket = false;
  /** Messages given to send() before the hello went out; they follow it, in order. */
  const base::Array<protocol::ClientMessage> waiting = {};

 public:
  Connection(
      std::string url, base::Ref<Transport> transport, base::Ref<Store> store,
      base::Fn<base::Null<std::string>()> ticket = []() -> base::Null<std::string> { return base::none; });
  void connect(std::string name, double now);
  /** Closes the connection, if there is one, and opens a new one at once (a new hello, with or without a ticket). */
  void reconnect(double now);
  /**
   * Another server from now on: the connection is closed, the session token is the one kept under `tokenKey`, and
   * nothing is opened until `connect`. An empty `tokenKey` is the usual one.
   */
  void retarget(std::string url, std::string tokenKey = "");
  /** The sign-in state changed: if the connection says otherwise, it is opened again with a hello that fits. */
  void syncAccount(bool signedIn, double now);
  /**
   * Takes what arrived, keeps the connection alive, and returns the server's messages in order. `foreground` is
   * false while the game's window is hidden: no pings then (net.ts, visibilitychange).
   */
  base::Array<base::Json> poll(double now, bool foreground = true);
  void send(protocol::ClientMessage msg);
  /** Sends a command and returns its number, which the server's acknowledgement echoes. */
  double command(sim::Command cmd);
  /** A command number for a command that is sent later (commandAs); the server only echoes numbers. */
  double reserve();
  void commandAs(double n, sim::Command cmd);
  void close();

 private:
  void write(protocol::ClientMessage msg);
  /** The first message of a connection: with an account's fresh one-time ticket, otherwise a guest's hello. */
  void hello();
  void closed();
  void open(double now);
  void countView(double bytes, bool key);
};

}  // namespace cl::client
