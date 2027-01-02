// The inside of native/net: one TCP connection with its input and output buffers, watched by the loop. WebSockets,
// the HTTP server's connections and the HTTP client are built on it. Platform code; nothing outside native/net
// includes this file.
#pragma once

#include <string>
#include <string_view>

#include "net/detail.h"
#include "net/loop.h"

namespace cl::net::detail {

class Stream : public Pollable, public base::Self {
 public:
  /** Reads of 64 KiB one connection makes in one turn of the loop at most, so that a fast sender leaves the others time. */
  static constexpr int READS_PER_TURN = 4;
  /**
   * Milliseconds a connection that was refused or answered for the last time may take to end from the other side; then
   * the socket is dropped. A peer that never closes would hold a descriptor for ever otherwise.
   */
  static constexpr double LINGER_TIMEOUT = 5000;

  ~Stream() override;
  Fd fd() override { return fd_; }
  bool wantsWrite() override { return connecting_ || !out_.empty(); }
  bool wantsRead() override { return !connecting_ && !inputEnded_; }
  bool keepsAlive() override { return true; }
  void ready(bool readable, bool writable, bool failed) override;

  /** Bytes waiting to be taken by the operating system. */
  [[nodiscard]] std::size_t buffered() const { return out_.size(); }
  [[nodiscard]] bool isOpen() const { return fd_ != NO_FD; }

 protected:
  /** Starts watching an open connection (accepted, or handed over) or one that is connecting. */
  void begin(Fd fd, bool connecting);
  /** Queues bytes and writes what the system takes now. */
  void write(std::string_view bytes);
  /** Closes the socket now; `onClosed` follows once. */
  void destroy();
  /**
   * Writes what is queued, then ends the writing side; the socket closes when the other side ends too (or `destroy`).
   * Whoever calls it has a timer running that calls `destroy`: the other side may never end.
   */
  void endAfterFlush();
  /** Takes the socket away from this stream without closing it (an upgrade hands it to a WebSocket). */
  Fd detach();

  /** The connection was made (client side). */
  virtual void onConnected() {}
  /** The connection could not be made. `onClosed` follows. */
  virtual void onConnectFailed(const std::string& /*why*/) {}
  /**
   * New bytes are in `in_`: called after every read, at most READS_PER_TURN times in one turn of the loop, and no more
   * in this turn once `wantsRead` says no.
   */
  virtual void onInput() = 0;
  /** Output that had to wait has been taken by the operating system, all of it. */
  virtual void onDrained() {}
  /** The other side ended its writing side (or the connection broke: `broken`). The default closes the socket. */
  virtual void onEndOfInput(bool broken);
  /** The socket is closed; called once. */
  virtual void onClosed() {}

  std::string in_;
  std::string remote_;

 private:
  void flush();

  Fd fd_ = NO_FD;
  std::string out_;
  bool connecting_ = false;
  bool inputEnded_ = false;
  bool endRequested_ = false;
  bool writeShut_ = false;
  bool closedCalled_ = false;
};

}  // namespace cl::net::detail
