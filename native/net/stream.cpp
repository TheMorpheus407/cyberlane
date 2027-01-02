// One TCP connection watched by the loop: connecting, reading into a buffer, writing from one, ending and closing.
#include "net/stream.h"

namespace cl::net::detail {

Stream::~Stream() {
  if (fd_ != NO_FD) closeSocket(fd_);
}

void Stream::begin(Fd fd, bool connecting) {
  fd_ = fd;
  connecting_ = connecting;
  watch(base::self(this));
}

void Stream::ready(bool readable, bool writable, bool failed) {
  if (fd_ == NO_FD) return;
  if (connecting_) {
    if (!writable && !failed) return;
    const int error = connectResult(fd_);
    if (error != 0 || (failed && !writable)) {
      onConnectFailed(error != 0 ? "connection " + connectFailure(error) + " (" + std::to_string(error) + ")" : "connection failed");
      destroy();
      return;
    }
    connecting_ = false;
    onConnected();
    if (fd_ == NO_FD) return;
  }
  if (writable && !out_.empty()) {
    flush();
    if (fd_ != NO_FD && out_.empty()) onDrained();
    if (fd_ == NO_FD) return;
  }
  if (readable && !inputEnded_) {
    char buffer[65536];
    // The first read is made whatever `wantsRead` says: a connection that hung up is reported as readable all the same.
    for (int reads = 0; reads < READS_PER_TURN && fd_ != NO_FD && !inputEnded_ && (reads == 0 || wantsRead()); reads++) {
      const std::ptrdiff_t n = readSome(fd_, buffer, sizeof buffer);
      if (n > 0) {
        in_.append(buffer, static_cast<std::size_t>(n));
        onInput();
        if (static_cast<std::size_t>(n) < sizeof buffer) return;
        continue;
      }
      // Nothing to read although the system reported the socket failed or hung up: nothing will come any more, and
      // poll would report it again at once, turn after turn.
      if (n == -1 && !(failed && reads == 0)) return;
      inputEnded_ = true;
      onEndOfInput(n != 0);
      return;
    }
    return;
  }
  if (failed && !readable) {
    inputEnded_ = true;
    onEndOfInput(true);
  }
}

void Stream::write(std::string_view bytes) {
  if (fd_ == NO_FD || writeShut_) return;
  out_.append(bytes);
  if (!connecting_) flush();
}

void Stream::flush() {
  while (!out_.empty() && fd_ != NO_FD) {
    const std::ptrdiff_t n = writeSome(fd_, out_.data(), out_.size());
    if (n == -1) return;
    if (n == -2) {
      out_.clear();
      inputEnded_ = true;
      onEndOfInput(true);
      return;
    }
    out_.erase(0, static_cast<std::size_t>(n));
  }
  if (out_.empty() && endRequested_ && !writeShut_ && fd_ != NO_FD) {
    writeShut_ = true;
    shutdownWrite(fd_);
    if (inputEnded_) destroy();
  }
}

void Stream::endAfterFlush() {
  endRequested_ = true;
  if (!connecting_) flush();
}

void Stream::destroy() {
  if (fd_ == NO_FD) {
    if (!closedCalled_) {
      closedCalled_ = true;
      onClosed();
    }
    return;
  }
  const auto keep = base::self(this);
  unwatch(this);
  closeSocket(fd_);
  fd_ = NO_FD;
  out_.clear();
  if (!closedCalled_) {
    closedCalled_ = true;
    onClosed();
  }
}

Fd Stream::detach() {
  const Fd fd = fd_;
  unwatch(this);
  fd_ = NO_FD;
  closedCalled_ = true;
  return fd;
}

void Stream::onEndOfInput(bool /*broken*/) {
  destroy();
}

}  // namespace cl::net::detail
