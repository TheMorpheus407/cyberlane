// The loop a program runs on, and its timers. One loop per thread, made on first use; everything of native/net that
// waits (sockets, timers, HTTP) is driven by the loop of the thread that made it, as Node drives a JavaScript
// program. Objects of native/net belong to that thread (base's reference counts are not atomic).
//
//   setTimeout(() => f(), 500)              net::setTimeout([=] { f(); }, 500)
//   clearTimeout(t)                          net::clearTimeout(t)
//   setInterval(() => f(), 1000)             net::setInterval([=] { f(); }, 1000)
//   t.unref()                                t->unref()
//   setImmediate(() => f())                  net::setImmediate([=] { f(); })
//   await somethingThatResolvesLater         net::runUntil([&] { return done; }, ms): the loop runs until it holds
//   process.on("SIGINT", stop)               net::onInterrupt([=] { stop(); })
//
// A program's main is `... set up ...; net::run();`. A test (where TypeScript awaits) runs the loop until what it
// waits for has happened: `runUntil`. A host that has its own frame loop (the Unreal client) calls `runOnce(0)` once
// per frame instead and never blocks.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::net {

/** A timer made by setTimeout or setInterval; `t == nullptr` for none. */
class Timer {
 public:
  virtual ~Timer() = default;
  /** The timer no longer keeps `run()` going (Node's `unref`); it still fires while the loop runs for other reasons. */
  virtual void unref() = 0;
  /** It keeps `run()` going again (the default). */
  virtual void ref() = 0;
  /** True until it fired (a timeout) or was cleared. */
  virtual bool active() = 0;
};

/** Runs `fn` once, `ms` milliseconds from now (at the earliest; 0 and less: on the next turn of the loop). */
base::Ref<Timer> setTimeout(base::Fn<void()> fn, double ms);
/** Runs `fn` every `ms` milliseconds (at least 1), until cleared. A late loop does not run it twice to catch up. */
base::Ref<Timer> setInterval(base::Fn<void()> fn, double ms);
/** Stops a timer; a timer that already fired, was cleared or is null is fine. */
void clearTimeout(base::Ref<Timer> timer);
void clearInterval(base::Ref<Timer> timer);
/** Runs `fn` on the next turn of the loop, after what is running now, before timers that are due later. */
void setImmediate(base::Fn<void()> fn);

/** Milliseconds on the loop's clock (monotonic; the same clock as base::nowMs). */
double now();

/**
 * Runs the loop until `stop()` is called or nothing keeps it going any more: no open socket, no listening server, no
 * timer that is not unref'd, nothing posted. What a callback throws ends `run()` with that exception.
 */
void run();
/**
 * Runs the loop until `done()` holds (it is asked before the first wait and after every event), at most `timeoutMs`
 * milliseconds. Returns whether it holds. This is how code that waited with `await` is written here: the loop serves
 * every socket and timer of the thread meanwhile, exactly as Node does while a promise is pending.
 */
bool runUntil(base::Fn<bool()> done, double timeoutMs);
/** Runs the loop for `ms` milliseconds (`await sleep(ms)`). */
void runFor(double ms);
/**
 * One turn: waits at most `timeoutMs` (0: not at all) for something to happen, then runs what is ready and what fell
 * due. Returns whether anything ran. For a host that has a loop of its own.
 */
bool runOnce(double timeoutMs);
/** Makes `run()` return after the callback that called it. */
void stop();

/**
 * `fn` runs on this thread's loop when the process is asked to end (SIGINT or SIGTERM; Ctrl+C or the console closing on
 * Windows). Without a handler the process ends as usual. Set once per program, from the thread that runs the loop.
 */
void onInterrupt(base::Fn<void()> fn);

}  // namespace cl::net
