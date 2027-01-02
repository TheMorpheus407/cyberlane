// The inside of native/net: sockets of the operating system, the loop's registry and small codecs. Platform code, not
// translated code: it uses the machine's integer types and the standard library. Nothing outside native/net includes
// this file.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "base/base.h"
#include "net/websocket.h"

namespace cl::net::detail {

// ---- sockets --------------------------------------------------------------------------------------------------------

/** A socket of the operating system (`int` on POSIX, `SOCKET` on Windows), held as a number. */
using Fd = std::intptr_t;
inline constexpr Fd NO_FD = -1;

/** Starts the socket library once per process (Windows); nothing on POSIX. */
void startSockets();

/** Why the last socket call failed, as text. */
std::string lastSocketError();

/** Opens a listening TCP socket; throws base::Error. Returns the socket and fills `port` with the port it got. */
Fd listenTcp(const std::string& host, int port, int& boundPort);
/** Accepts one connection, non-blocking; NO_FD if none is waiting or it failed. `address`: the peer's address. */
Fd acceptTcp(Fd listener, std::string& address);
/**
 * True if the last socket call failed because the process or the machine has no descriptor or memory left for another
 * socket. A connection that `acceptTcp` could not take for that reason waits on, and the listener stays readable.
 */
bool outOfSockets();
/**
 * Starts a non-blocking connection to host:port (the name looked up first, blocking). Throws base::Error if the
 * name cannot be resolved or no socket can be made. The connection completes when the socket becomes writable.
 */
Fd connectTcp(const std::string& host, int port, std::string& address);
/** The pending error of a socket that was connecting: 0 if it connected. */
int connectResult(Fd fd);
/**
 * Why a connection was not made, in one word: "refused" (the machine answered, nothing listens on the port),
 * "unreachable" (no way to the machine or its network), "timed out" (no answer at all), else "failed".
 */
std::string connectFailure(int error);
/** Reads up to `size` bytes. >0: bytes read; 0: the other side closed; -1: nothing now (would block); -2: failed. */
std::ptrdiff_t readSome(Fd fd, char* into, std::size_t size);
/** Writes up to `size` bytes. >=0: bytes taken; -1: nothing now; -2: failed. */
std::ptrdiff_t writeSome(Fd fd, const char* from, std::size_t size);
/** Ends the writing side (the other side reads end of stream). */
void shutdownWrite(Fd fd);
void closeSocket(Fd fd);

// ---- the loop's registry ---------------------------------------------------------------------------------------------

/** Something the loop watches: a socket and what to do when it is ready. Held by the loop while registered. */
class Pollable {
 public:
  virtual ~Pollable() = default;
  virtual Fd fd() = 0;
  /** Wants to be told when the socket can be written (output is waiting, or a connection is being made). */
  virtual bool wantsWrite() = 0;
  /** Wants to be told when the socket can be read. */
  virtual bool wantsRead() { return true; }
  /** Keeps `run()` going while registered (an open connection, a listening server). */
  virtual bool keepsAlive() { return true; }
  /** The socket is ready: readable, writable, or failed/hung up (both flags may be set). */
  virtual void ready(bool readable, bool writable, bool failed) = 0;
};

/** The loop of this thread watches `target` until `unwatch`. */
void watch(base::Ref<Pollable> target);
void unwatch(Pollable* target);

// ---- WebSockets -------------------------------------------------------------------------------------------------------

/** The server's end of a connection whose handshake was answered: the socket and what was read after the handshake. */
base::Ref<WebSocket> adoptServerSocket(Fd fd, std::string leftover, std::string remote, base::Ref<WebSocketOptions> options);
/** Sec-WebSocket-Accept for a Sec-WebSocket-Key. */
std::string acceptKey(const std::string& key);

// ---- codecs -----------------------------------------------------------------------------------------------------------

/** SHA-1 of bytes, 20 bytes (the WebSocket handshake needs it; nothing else may). */
std::string sha1(std::string_view bytes);
std::string base64(std::string_view bytes);
/** True if the bytes are well-formed UTF-8 (no surrogates, no overlong forms), as a text frame must be. */
bool validUtf8(std::string_view bytes);
/** `n` bytes from the operating system's random source (mask keys, handshake keys; never the rules). */
std::string randomBytes(std::size_t n);
/** Lower case of ASCII letters. */
std::string lower(std::string_view text);
/** A header's value without the blanks and tabs around it. */
std::string_view trim(std::string_view text);
/** True if a comma-separated header value has the token (case-insensitive): "keep-alive, Upgrade" has "upgrade". */
bool hasToken(std::string_view value, std::string_view token);
/** The text of an HTTP status ("Not Found" for 404). */
std::string statusText(int status);

}  // namespace cl::net::detail
