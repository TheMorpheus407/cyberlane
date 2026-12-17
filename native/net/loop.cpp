// The loop of a thread: sockets watched with poll (WSAPoll on Windows), timers ordered by time, immediates, and the
// interrupt of the process through a wake-up socket. One per thread, made on first use.
#include "net/loop.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <deque>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "net/detail.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <unistd.h>
#endif

namespace cl::net {

namespace {

class TimerImpl;

struct LoopState {
  std::map<std::pair<double, std::uint64_t>, base::Ref<TimerImpl>> timers;
  std::uint64_t nextSeq = 0;
  std::deque<base::Fn<void()>> immediates;
  std::vector<base::Ref<detail::Pollable>> watches;
  bool stopping = false;
  base::Fn<void()> interrupt;
};

LoopState& state() {
  static thread_local std::unique_ptr<LoopState> s;
  if (!s) s = std::make_unique<LoopState>();
  return *s;
}

class TimerImpl : public Timer, public base::Self {
 public:
  TimerImpl(base::Fn<void()> fn, double at, double interval) : fn_(std::move(fn)), at_(at), interval_(interval) {}

  void unref() override { refd_ = false; }
  void ref() override { refd_ = true; }
  bool active() override { return active_; }

  void schedule(double at) {
    LoopState& s = state();
    at_ = at;
    seq_ = s.nextSeq++;
    s.timers.emplace(std::make_pair(at_, seq_), base::self(this));
    active_ = true;
  }
  void cancel() {
    // The function goes with the timer: what it holds (often the object that owns the timer) is let go.
    fn_ = nullptr;
    if (!active_) return;
    active_ = false;
    state().timers.erase(std::make_pair(at_, seq_));
  }
  /** Runs the timer that fell due (it was taken out of the map by the caller). */
  void fire() {
    if (interval_ > 0) {
      const double next = at_ + interval_;
      schedule(next > now() ? next : now() + interval_);
    } else {
      active_ = false;
    }
    const base::Fn<void()> fn = fn_;
    if (interval_ <= 0) fn_ = nullptr;
    fn();
  }
  [[nodiscard]] bool refd() const { return refd_; }
  [[nodiscard]] std::uint64_t seq() const { return seq_; }
  [[nodiscard]] double at() const { return at_; }

 private:
  base::Fn<void()> fn_;
  double at_;
  double interval_;
  std::uint64_t seq_ = 0;
  bool active_ = false;
  bool refd_ = true;
};

// ---- the interrupt ----------------------------------------------------------------------------------------------------

std::atomic<detail::Fd> wakeWriter{detail::NO_FD};

#ifdef _WIN32
BOOL WINAPI consoleHandler(DWORD /*kind*/) {
  const detail::Fd w = wakeWriter.load();
  if (w == detail::NO_FD) return FALSE;
  const char byte = 1;
  send(static_cast<SOCKET>(w), &byte, 1, 0);
  return TRUE;
}
#else
void signalHandler(int /*signal*/) {
  const detail::Fd w = wakeWriter.load();
  if (w == detail::NO_FD) return;
  const char byte = 1;
  const ssize_t ignored = write(static_cast<int>(w), &byte, 1);
  (void)ignored;
}
#endif

/** The reading end of the wake-up channel: when a byte arrives, the interrupt handler runs on the loop. */
class WakeReader : public detail::Pollable {
 public:
  explicit WakeReader(detail::Fd fd) : fd_(fd) {}
  detail::Fd fd() override { return fd_; }
  bool wantsWrite() override { return false; }
  bool keepsAlive() override { return false; }
  void ready(bool /*readable*/, bool /*writable*/, bool /*failed*/) override {
    char buffer[64];
#ifdef _WIN32
    while (recv(static_cast<SOCKET>(fd_), buffer, sizeof buffer, 0) > 0) {
    }
#else
    while (read(static_cast<int>(fd_), buffer, sizeof buffer) > 0) {
    }
#endif
    const base::Fn<void()> fn = state().interrupt;
    if (fn) fn();
  }

 private:
  detail::Fd fd_;
};

/** Makes the wake-up channel: a pipe on POSIX, a pair of connected loopback sockets on Windows. */
void makeWakeChannel() {
  detail::Fd readEnd = detail::NO_FD;
  detail::Fd writeEnd = detail::NO_FD;
#ifdef _WIN32
  detail::startSockets();
  int port = 0;
  const detail::Fd listener = detail::listenTcp("127.0.0.1", 0, port);
  std::string address;
  writeEnd = detail::connectTcp("127.0.0.1", port, address);
  for (int i = 0; i < 1000 && readEnd == detail::NO_FD; i++) {
    readEnd = detail::acceptTcp(listener, address);
    if (readEnd == detail::NO_FD) Sleep(1);
  }
  detail::closeSocket(listener);
  if (readEnd == detail::NO_FD) base::fail("cannot make the wake-up channel");
#else
  int fds[2];
  if (pipe(fds) != 0) base::fail("cannot make the wake-up channel: " + detail::lastSocketError());
  for (const int fd : fds) {
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    fcntl(fd, F_SETFD, FD_CLOEXEC);
  }
  readEnd = fds[0];
  writeEnd = fds[1];
#endif
  wakeWriter.store(writeEnd);
  detail::watch(base::create<WakeReader>(readEnd));
}

// ---- one turn ---------------------------------------------------------------------------------------------------------

bool alive() {
  LoopState& s = state();
  if (!s.immediates.empty()) return true;
  for (const auto& w : s.watches) {
    if (w && w->keepsAlive()) return true;
  }
  for (const auto& [key, timer] : s.timers) {
    if (timer->refd()) return true;
  }
  return false;
}

void sleepMs(double ms) {
  if (ms <= 0) return;
#ifdef _WIN32
  Sleep(static_cast<DWORD>(std::ceil(ms)));
#else
  poll(nullptr, 0, static_cast<int>(std::ceil(ms)));
#endif
}

/** Waits at most `waitMs` for the watched sockets and dispatches what is ready. True if anything was dispatched. */
bool pollSockets(double waitMs) {
  LoopState& s = state();
  // Watches removed during the last turn are dropped now.
  s.watches.erase(std::remove_if(s.watches.begin(), s.watches.end(), [](const base::Ref<detail::Pollable>& w) { return !w; }), s.watches.end());
  std::vector<base::Ref<detail::Pollable>> targets;
#ifdef _WIN32
  std::vector<WSAPOLLFD> fds;
#else
  std::vector<pollfd> fds;
#endif
  for (const auto& w : s.watches) {
    const short events = static_cast<short>((w->wantsRead() ? POLLIN : 0) | (w->wantsWrite() ? POLLOUT : 0));
#ifdef _WIN32
    WSAPOLLFD p{};
    p.fd = static_cast<SOCKET>(w->fd());
#else
    pollfd p{};
    p.fd = static_cast<int>(w->fd());
#endif
    p.events = events;
    fds.push_back(p);
    targets.push_back(w);
  }
  const int timeout = waitMs < 0 ? -1 : static_cast<int>(std::min(std::ceil(waitMs), 2147483647.0));
  if (fds.empty()) {
    sleepMs(timeout < 0 ? 100 : timeout);
    return false;
  }
#ifdef _WIN32
  const int n = WSAPoll(fds.data(), static_cast<ULONG>(fds.size()), timeout);
#else
  const int n = poll(fds.data(), static_cast<nfds_t>(fds.size()), timeout);
#endif
  if (n <= 0) return false;
  bool any = false;
  for (std::size_t i = 0; i < fds.size(); i++) {
    const short r = fds[i].revents;
    if (r == 0) continue;
    // A target that was unwatched by an earlier callback of this turn is not told any more.
    const bool stillWatched = std::any_of(s.watches.begin(), s.watches.end(), [&](const base::Ref<detail::Pollable>& w) { return w == targets[i]; });
    if (!stillWatched) continue;
    any = true;
    targets[i]->ready((r & (POLLIN | POLLHUP)) != 0, (r & POLLOUT) != 0, (r & (POLLERR | POLLHUP | POLLNVAL)) != 0);
  }
  return any;
}

bool runTimers() {
  LoopState& s = state();
  if (s.timers.empty()) return false;
  const double t = now();
  const std::uint64_t limit = s.nextSeq;
  // The timers due now, in order of time; one made or rescheduled by these callbacks runs in the next turn.
  std::vector<base::Ref<TimerImpl>> due;
  for (auto it = s.timers.begin(); it != s.timers.end() && it->first.first <= t; ++it) due.push_back(it->second);
  bool any = false;
  for (const auto& timer : due) {
    if (!timer->active() || timer->seq() >= limit) continue;
    s.timers.erase(std::make_pair(timer->at(), timer->seq()));
    timer->fire();
    any = true;
  }
  return any;
}

bool runImmediates() {
  LoopState& s = state();
  std::size_t count = s.immediates.size();
  bool any = false;
  while (count-- > 0 && !s.immediates.empty()) {
    const base::Fn<void()> fn = std::move(s.immediates.front());
    s.immediates.pop_front();
    any = true;
    fn();
  }
  return any;
}

double untilNextTimer() {
  LoopState& s = state();
  if (s.timers.empty()) return -1;
  return std::max(0.0, s.timers.begin()->first.first - now());
}

}  // namespace

namespace detail {

void watch(base::Ref<Pollable> target) {
  state().watches.push_back(std::move(target));
}

void unwatch(Pollable* target) {
  for (auto& w : state().watches) {
    if (w && &*w == target) w = nullptr;
  }
}

}  // namespace detail

base::Ref<Timer> setTimeout(base::Fn<void()> fn, double ms) {
  const auto timer = base::create<TimerImpl>(std::move(fn), 0, 0);
  // As in Node: a delay below 1 ms (or not a number) is 1 ms.
  const double delay = std::isfinite(ms) && ms >= 1 ? ms : 1;
  timer->schedule(now() + delay);
  return timer;
}

base::Ref<Timer> setInterval(base::Fn<void()> fn, double ms) {
  const double every = std::isfinite(ms) && ms >= 1 ? ms : 1;
  const auto timer = base::create<TimerImpl>(std::move(fn), 0, every);
  timer->schedule(now() + every);
  return timer;
}

void clearTimeout(base::Ref<Timer> timer) {
  if (!timer) return;
  if (const auto impl = timer.as<TimerImpl>()) impl->cancel();
}

void clearInterval(base::Ref<Timer> timer) {
  clearTimeout(std::move(timer));
}

void setImmediate(base::Fn<void()> fn) {
  state().immediates.push_back(std::move(fn));
}

double now() {
  return base::nowMs();
}

bool runOnce(double timeoutMs) {
  LoopState& s = state();
  double wait = timeoutMs < 0 ? -1 : timeoutMs;
  if (!s.immediates.empty()) wait = 0;
  const double timer = untilNextTimer();
  if (timer >= 0 && (wait < 0 || timer < wait)) wait = timer;
  bool any = pollSockets(wait);
  any = runTimers() || any;
  any = runImmediates() || any;
  return any;
}

void run() {
  LoopState& s = state();
  s.stopping = false;
  while (!s.stopping && alive()) runOnce(-1);
  s.stopping = false;
}

bool runUntil(base::Fn<bool()> done, double timeoutMs) {
  const double deadline = now() + timeoutMs;
  while (!done()) {
    const double left = deadline - now();
    if (left <= 0) return false;
    runOnce(left);
  }
  return true;
}

void runFor(double ms) {
  const double deadline = now() + ms;
  for (;;) {
    const double left = deadline - now();
    if (left <= 0) return;
    runOnce(left);
  }
}

void stop() {
  state().stopping = true;
}

void onInterrupt(base::Fn<void()> fn) {
  LoopState& s = state();
  const bool first = !s.interrupt;
  s.interrupt = std::move(fn);
  if (!first) return;
  makeWakeChannel();
#ifdef _WIN32
  SetConsoleCtrlHandler(consoleHandler, TRUE);
  // A program without a console of its own (a match server started by the game) takes no Ctrl+C: whoever started it
  // asks it to stop through an event named after its process (net/process.cpp sets it), as SIGTERM does elsewhere.
  const std::wstring name = L"Local\\cyberlane-stop-" + std::to_wstring(GetCurrentProcessId());
  if (const HANDLE stopEvent = CreateEventW(nullptr, TRUE, FALSE, name.c_str())) {
    const HANDLE watcher = CreateThread(
        nullptr, 0,
        [](LPVOID event) -> DWORD {
          if (WaitForSingleObject(static_cast<HANDLE>(event), INFINITE) == WAIT_OBJECT_0) consoleHandler(0);
          return 0;
        },
        stopEvent, 0, nullptr);
    if (watcher != nullptr) CloseHandle(watcher);
  }
#else
  struct sigaction action{};
  action.sa_handler = signalHandler;
  sigemptyset(&action.sa_mask);
  sigaction(SIGINT, &action, nullptr);
  sigaction(SIGTERM, &action, nullptr);
#endif
}

}  // namespace cl::net
