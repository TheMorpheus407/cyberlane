// One live match: the world, the real-time tick, command windows, bots, per-seat views and the command log.
//
// Timing. The world advances one tick per 1/30 s (times `speed`, which only tests change). Right after the tick
// that ends a window, synchronously: the window's log line is closed, the state hash of the new window is taken,
// every seat's view is built once, bots answer theirs, humans are sent theirs. Commands that arrive afterwards
// are stamped with the new window and take effect at its end, exactly as in the headless runner, so the log
// replays with `npm run replay`.
#pragma once

#include <string>

#include "base/base.h"
#include "bots/api.h"
#include "league/content.h"
#include "league/log.h"
#include "net/loop.h"
#include "protocol/snapshot.h"
#include "protocol/windowViews.h"
#include "server/basis.h"
#include "server/matchlog.h"
#include "sim/context.h"
#include "sim/systems/events.h"
#include "sim/types.h"

namespace cl::server {

CL_ENUM(SeatPlanTag, human, bot);

struct SeatPlanHuman {
  SeatPlanTag kind = SeatPlanTag::human;
};
CL_FIELDS(SeatPlanHuman, kind);
CL_TAG(SeatPlanHuman, kind);

struct SeatPlanBot {
  SeatPlanTag kind = SeatPlanTag::bot;
  std::string bot;
  std::string lane;
};
CL_FIELDS(SeatPlanBot, kind, bot, lane);
CL_TAG(SeatPlanBot, kind);

using SeatPlan = base::Union<SeatPlanHuman, SeatPlanBot>;

/**
 * Commands one seat may submit per window. Below the core's own buffer limit (16 waiting per seat, which can hold
 * two windows at a boundary), so that the core never drops a command the log did not see.
 */
inline constexpr double MAX_COMMANDS_PER_WINDOW = 6;

/**
 * The clock the tick loop reads and waits on. Real time by default; tests hand in a clock they move themselves
 * (packages/server/test/clock.ts), so that what the loop does at a given time is checked without the machine's pace.
 */
class MatchClock {
 public:
  virtual ~MatchClock() = default;
  /** Milliseconds, monotonic. */
  virtual double now() = 0;
  virtual base::Ref<net::Timer> setTimeout(base::Fn<void()> fn, double ms) = 0;
  virtual void clearTimeout(base::Ref<net::Timer> handle) = 0;
};

base::Ref<MatchClock> REAL_CLOCK();

class LiveMatch;

struct LiveMatchOptions {
  base::Ref<league::MatchContent> content;
  /** What matches with this content share, if the caller keeps it; else the match makes its own. */
  base::Opt<base::Ref<MatchBasis>> basis = base::none;
  double seed;
  base::Array<SeatPlan> seats;
  /** 1 = real time. Tests run the clock faster. */
  base::Opt<double> speed = base::none;
  /** Default REAL_CLOCK. */
  base::Opt<base::Ref<MatchClock>> clock = base::none;
  /** Path of the command log, or null for none. */
  base::Opt<base::Null<std::string>> logFile = base::none;
  /** The limits the log is held to; none if absent. */
  base::Opt<base::Ref<MatchLogStore>> logStore = base::none;
  /** A human seat's view at a window boundary (and once more at the end of the match). */
  base::Opt<base::Fn<void(double seat, protocol::Snapshot snapshot, base::Array<sim::ViewEvent> events)>> onView = base::none;
  base::Opt<base::Fn<void(base::Ref<LiveMatch> match)>> onEnd = base::none;
  /** Test hook: called at every window boundary after the views were built, with the world as it is then. */
  base::Opt<base::Fn<void(base::Ref<LiveMatch> match)>> onBoundary = base::none;
  base::Opt<base::Fn<void(double seat, base::Json err)>> onBotError = base::none;
  /** An exception inside the tick loop; the match is ended as aborted. */
  base::Opt<base::Fn<void(base::Json err)>> onError = base::none;
};
CL_FIELDS(LiveMatchOptions, content, basis, seed, seats, speed, clock, logFile, logStore, onView, onEnd, onBoundary, onBotError, onError);

struct SubmitResultTrue {
  bool ok = true;
  double window;
  double seq;
};
CL_FIELDS(SubmitResultTrue, ok, window, seq);
CL_TAG(SubmitResultTrue, ok);

CL_ENUM(SubmitResultFalseCode, notRunning, matchOver, rateLimited, badCommand, notSeated);

struct SubmitResultFalse {
  bool ok = false;
  SubmitResultFalseCode code;
};
CL_FIELDS(SubmitResultFalse, ok, code);
CL_TAG(SubmitResultFalse, ok);

using SubmitResult = base::Union<SubmitResultTrue, SubmitResultFalse>;

struct MatchStats {
  double windows;
  double commands;
  /** Commands refused before they reached the core (rate limit, wrong seat, after the end). */
  double refused;
  /** Wall time of one boundary (hash, views, bots, sending), in milliseconds. */
  double boundaryMsMax;
  double boundaryMsTotal;
  /** Times the loop fell so far behind that it dropped the backlog instead of fast-forwarding. */
  double lateResets;
  /** Ticks that ran more than a tick late, and those of a dropped backlog: the sign of a machine that is too slow. */
  double lateTicks;
};
CL_FIELDS(MatchStats, windows, commands, refused, boundaryMsMax, boundaryMsTotal, lateResets, lateTicks);

CL_ENUM(LiveMatchWinnerName, A, B, draw);

class LiveMatch : public base::Self {
 public:
  base::Ref<sim::MatchContext> ctx;
  base::Ref<sim::World> world;
  base::Ref<league::MatchContent> content;
  double seed;
  base::Array<SeatPlan> seats;
  base::Ref<MatchStats> stats =
      base::make<MatchStats>({.windows = 0, .commands = 0, .refused = 0, .boundaryMsMax = 0, .boundaryMsTotal = 0, .lateResets = 0, .lateTicks = 0});
  /** True between start() and the end of the match (or stop()). */
  bool running = false;
  bool ended = false;
  bool aborted = false;

 private:
  /** The humans were sent the view of the start before the clock (showStart); the first boundary does not repeat it. */
  bool shownStart = false;

  base::Array<base::Null<base::Ref<bots::Bot>>> bots;
  base::Array<double> perWindow;
  const base::Ref<protocol::ShownDefinitions> definitions = base::create<protocol::ShownDefinitions>();
  base::Null<base::Ref<MatchLogWriter>> log = base::none;
  base::Ref<LiveMatchOptions> opts;
  double tickMs;
  double maxCatchUp;
  base::Null<base::Ref<league::LogWindow>> entry = base::none;
  base::Ref<MatchClock> clock;
  base::Ref<net::Timer> timer = nullptr;
  double nextAt = 0;

 public:
  explicit LiveMatch(base::Ref<LiveMatchOptions> opts);
  /** The command log, once the clock runs: a match that never started leaves no file. */
  base::Null<std::string> logFile();
  /** Why the log is missing or incomplete, or null. */
  base::Null<std::string> logError();
  double window();
  base::Null<LiveMatchWinnerName> winnerName();
  void start();
  /**
   * Before the clock runs: the view of the start for one human seat, or for all, so that a loading client draws the
   * match behind its loading screen. Nothing can change before the clock, so it is the view the clock's first
   * boundary would send.
   */
  void showStart(base::Opt<double> seat = base::none);
  /**
   * Accepts a command for a seat into the current window, after the protocol check. Returns the window it was
   * stamped with and its sequence number in the core.
   */
  SubmitResult submit(double seat, base::Json raw);
  /** Ends the match early (room closed). Completes the current window so that the log replays to the same state. */
  void stop();
  /** Advances the match by `ticks` ticks right now, ignoring the clock (tests). */
  void advance(double ticks);

 private:
  void openLog();
  void schedule();
  void clearTimer();
  void loop();
  void tick();
  /** `toHumans` false: the humans have this window's view already (the start, see showStart). */
  void boundary(bool toHumans = true);
  /** A bot gets exactly what a remote client reconstructs from its messages, and its commands take the same path. */
  void runBot(double seat, base::Ref<bots::Bot> bot, base::Ref<sim::PlayerView> view);
  void finish(bool aborted, bool sendFinalViews);
  /** The views of this moment. */
  protocol::WindowViews views();
  void sendView(double seat, protocol::WindowViews& views);
};

}  // namespace cl::server
