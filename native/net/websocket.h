// WebSocket connections (RFC 6455), one class for both ends. The game's protocol is JSON text, one message per frame
// (packages/protocol/src/codec.ts); this file carries frames and knows nothing of what is in them.
//
// The names are those of the `ws` package the TypeScript server and its tests use, so that code written against it
// reads the same here:
//
//   const ws = new WebSocket(url)                 const auto ws = net::connect(url)
//   ws.on("open", () => ...)                      ws->onOpen([=] { ... })
//   ws.on("message", (data, isBinary) => ...)     ws->onMessage([=](std::string data, bool isBinary) { ... })
//   ws.on("close", (code, reason) => ...)         ws->onClose([=](double code, std::string reason) { ... })
//   ws.on("error", (err) => ...)                  ws->onError([=](std::string message) { ... })
//   ws.on("pong", () => ...)                      ws->onPong([=] { ... })
//   ws.readyState === 1                           ws->readyState() == net::WebSocket::OPEN
//   ws.send(text)                                 ws->send(text)
//   ws.send(bytes, { binary: true })              ws->sendBinary(bytes)
//   ws.bufferedAmount                             ws->bufferedAmount()
//   ws.ping(), ws.close(code, reason), ws.terminate()        the same names
//
// The server side is made by an HttpServer's upgrade (http.h: `Upgrade::accept`). What is not done: compression
// (permessage-deflate; the TypeScript server switches it off too), extensions and subprotocols. A wss:// address is
// refused with an error until TLS is built in (port/design/port-host.md, "Open").
#pragma once

#include <string>

#include "base/base.h"
#include "net/url.h"

namespace cl::net {

/** Limits and extras of one connection. */
struct WebSocketOptions {
  /** Largest message (all frames of it together) that is accepted; above it the connection is closed with 1009. */
  base::Opt<double> maxPayload = base::none;
  /**
   * Most bytes that may wait for the other side to read them (`bufferedAmount`). A connection that has more waiting
   * when the next frame is to be sent is dropped, as `terminate` does, after an `onError`: a peer that never reads must
   * not fill the memory. One frame may be larger than this. Default DEFAULT_MAX_BUFFERED at the server's end, none at
   * the client's.
   */
  base::Opt<double> maxBufferedBytes = base::none;
  /** Client only: milliseconds the opening handshake may take before the connection fails. Default 10000. */
  base::Opt<double> handshakeTimeout = base::none;
  /** Client only: header lines sent with the opening handshake (an Origin, for example). */
  base::Opt<base::Record<std::string>> headers = base::none;
};
CL_FIELDS(WebSocketOptions, maxPayload, maxBufferedBytes, handshakeTimeout, headers);

/** Defaults of `WebSocketOptions`: 100 MiB, as in `ws`, 2 MiB and 10 s. */
inline constexpr double DEFAULT_MAX_PAYLOAD = 100 * 1024 * 1024;
inline constexpr double DEFAULT_MAX_BUFFERED = 2 * 1024 * 1024;
inline constexpr double DEFAULT_HANDSHAKE_TIMEOUT = 10000;
/** How long a closing handshake waits for the other side's close frame before the socket is dropped (as `ws`). */
inline constexpr double CLOSE_TIMEOUT = 30000;

class WebSocket {
 public:
  virtual ~WebSocket() = default;

  /** The states of `readyState()`, numbered as in the browser and in `ws`. */
  static constexpr double CONNECTING = 0;
  static constexpr double OPEN = 1;
  static constexpr double CLOSING = 2;
  static constexpr double CLOSED = 3;

  virtual double readyState() = 0;
  /** Sends a text frame (UTF-8). Ignored unless the connection is open. */
  virtual void send(const std::string& text) = 0;
  /** Sends a binary frame. Ignored unless the connection is open. */
  virtual void sendBinary(const std::string& bytes) = 0;
  /** Bytes handed to `send` that the operating system has not taken yet. */
  virtual double bufferedAmount() = 0;
  /** Sends a ping with a random payload; the pong that carries the same payload reaches `onPong`. */
  virtual void ping() = 0;
  /**
   * Starts the closing handshake with a code (1000 normal, 4000 to 4999 for the application) and a reason of at most
   * 123 bytes. `onClose` follows when the other side answered, or after CLOSE_TIMEOUT. Until then its messages still
   * arrive, as in `ws`; after CLOSE_POLICY none does, also not its close frame (`onClose` tells 1006 then), and the other
   * side has only a few seconds to end.
   */
  virtual void close(double code = 1000, const std::string& reason = "") = 0;
  /** Drops the connection at once, without a closing handshake; `onClose` follows with 1006. */
  virtual void terminate() = 0;

  /** Client: the handshake succeeded. Server side: never (the connection is open when it is handed out). */
  virtual void onOpen(base::Fn<void()> fn) = 0;
  /** A whole message: a text frame (`isBinary` false, the text checked to be UTF-8) or a binary one. */
  virtual void onMessage(base::Fn<void(std::string data, bool isBinary)> fn) = 0;
  /**
   * The other side answered the latest ping, told once per ping: it has read everything sent before it. A pong nobody
   * asked for, or one to an earlier ping, is ignored.
   */
  virtual void onPong(base::Fn<void()> fn) = 0;
  /**
   * The connection is gone, once, last of all events, from the loop (never inside `send`, `close` or `terminate`): the
   * code of the close frame (1005 if it had none), 1006 if it ended without one.
   */
  virtual void onClose(base::Fn<void(double code, std::string reason)> fn) = 0;
  /** Something went wrong (refused connection, broken frame, message too large); `onClose` follows. */
  virtual void onError(base::Fn<void(std::string message)> fn) = 0;

  /** The address of the other end as text (an IPv4 or IPv6 address). */
  virtual std::string remoteAddress() = 0;
};

/**
 * Opens a client connection to a ws:// address. Returns at once with a socket in CONNECTING; the outcome arrives as
 * `onOpen`, or `onError` and `onClose`. The host name is looked up before it returns.
 */
base::Ref<WebSocket> connect(const std::string& url, base::Opt<base::Ref<WebSocketOptions>> options = base::none);

/** Close codes of RFC 6455 used here. */
inline constexpr double CLOSE_NORMAL = 1000;
inline constexpr double CLOSE_GOING_AWAY = 1001;
inline constexpr double CLOSE_PROTOCOL_ERROR = 1002;
inline constexpr double CLOSE_NO_STATUS = 1005;
inline constexpr double CLOSE_ABNORMAL = 1006;
inline constexpr double CLOSE_INVALID_DATA = 1007;
inline constexpr double CLOSE_POLICY = 1008;
inline constexpr double CLOSE_TOO_BIG = 1009;
inline constexpr double CLOSE_INTERNAL = 1011;

}  // namespace cl::net
