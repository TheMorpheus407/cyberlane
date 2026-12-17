// One live match: the world, the real-time tick, command windows, bots, per-seat views and the command log.
//
// Timing. The world advances one tick per 1/30 s (times `speed`, which only tests change). Right after the tick
// that ends a window, synchronously: the window's log line is closed, the state hash of the new window is taken,
// every seat's view is built once, bots answer theirs, humans are sent theirs. Commands that arrive afterwards
// are stamped with the new window and take effect at its end, exactly as in the headless runner, so the log
// replays with `npm run replay`.
#include "server/match.h"

#include <exception>

#include "base/host.h"
#include "bots/index.h"
#include "protocol/validate.h"
#include "sim/systems/commands.h"
#include "sim/systems/hashState.h"
#include "sim/systems/step.h"
#include "sim/view/view.h"
#include "sim/world/world.h"

namespace cl::server {

template <class T>
static T cloneJson(T v);

namespace {
class RealClockObject : public MatchClock {
 public:
  double now() override { return net::now(); }
  base::Ref<net::Timer> setTimeout(base::Fn<void()> fn, double ms) override { return net::setTimeout(fn, ms); }
  void clearTimeout(base::Ref<net::Timer> handle) override { net::clearTimeout(handle); }
};
}  // namespace

base::Ref<MatchClock> REAL_CLOCK() {
  static thread_local const base::Ref<MatchClock> value = base::create<RealClockObject>();
  return value;
}

constexpr double TICK_RATE_FALLBACK = 30;

template <class T>
static T cloneJson(T v) {
  return base::deepClone(v);
}

LiveMatch::LiveMatch(base::Ref<LiveMatchOptions> opts) {
  this->opts = opts;
  clock = opts->clock.has() ? *opts->clock : REAL_CLOCK();
  content = opts->content;
  seed = opts->seed;
  ctx = sim::createContext(content->map, content->balance, content->mode, content->pricing);
  if (opts->seats.length() != ctx->seats) throw base::Error(base::cat("match needs ", ctx->seats, " seats, got ", opts->seats.length()));
  world = sim::createWorld(ctx, opts->seed);
  seats = opts->seats.slice();
  perWindow = base::Array<double>::filled(ctx->seats, 0);
  bots = seats.map([&](SeatPlan plan, double seat) -> base::Null<base::Ref<bots::Bot>> {
    if (!plan.is<SeatPlanBot>()) return base::none;
    const auto player = world->players[seat];
    return bots::createBot(plan.as<SeatPlanBot>()->bot, base::make<bots::BotInit>({
                                                            .seat = seat,
                                                            .team = sim::teamName(player->team),
                                                            .slot = player->slot,
                                                            .teamSize = ctx->teamSize,
                                                            .seed = opts->seed,
                                                            .tickRate = ctx->rules->tickRate,
                                                            .windowTicks = ctx->windowTicks,
                                                            // Each bot gets its own copy of the public content.
                                                            .map = cloneJson(ctx->map),
                                                            .balance = cloneJson(ctx->balance),
                                                            .mode = cloneJson(ctx->mode),
                                                            .pricing = cloneJson(opts->content->pricing),
                                                            .lane = plan.as<SeatPlanBot>()->lane,
                                                        }));
  });
  const double tickRate = base::truthyOr(ctx->rules->tickRate, TICK_RATE_FALLBACK);
  const double speed = opts->speed.orElse(1);
  tickMs = 1000 / (tickRate * speed);
  maxCatchUp = base::max(4, base::ceil(speed * 2));
  if (opts->logFile.has() && opts->logFile->has() && !(**opts->logFile).empty()) {
    const auto fingerprint = opts->content->fingerprint;
    log = base::create<MatchLogWriter>(
        **opts->logFile,
        base::make<league::LogHeader>({
            .type = "header",
            .format = league::LOG_FORMAT,
            .map = opts->content->mapId,
            .mode = opts->content->modeId,
            .seed = opts->seed,
            .tickRate = ctx->rules->tickRate,
            .windowTicks = ctx->windowTicks,
            .content = base::make<league::LogHeaderContent>(
                {.map = fingerprint->map, .balance = fingerprint->balance, .mode = fingerprint->mode, .pricing = fingerprint->pricing}),
        }));
  } else {
    log = base::none;
  }
}

base::Null<std::string> LiveMatch::logFile() {
  return log ? base::Null<std::string>(log->path) : base::none;
}

base::Null<std::string> LiveMatch::logError() {
  return log ? log->error : base::none;
}

double LiveMatch::window() {
  return sim::currentWindow(ctx, world);
}

base::Null<LiveMatchWinnerName> LiveMatch::winnerName() {
  const double w = world->winner;
  if (w == sim::WINNER_NONE) return base::none;
  return w == sim::WINNER_DRAW ? LiveMatchWinnerName::draw : *base::enumFrom<LiveMatchWinnerName>(base::str(sim::teamName(w)));
}

void LiveMatch::start() {
  if (running || ended) return;
  running = true;
  boundary(!shownStart);
  nextAt = clock->now() + tickMs;
  schedule();
}

/**
 * Before the clock runs: the view of the start for one human seat, or for all, so that a loading client draws the
 * match behind its loading screen. Nothing can change before the clock, so it is the view the clock's first
 * boundary would send.
 */
void LiveMatch::showStart(base::Opt<double> seat) {
  if (running || ended) return;
  shownStart = true;
  for (double i = 0; i < ctx->seats; i++) {
    if ((seat.has() && i != *seat) || seats[i].is<SeatPlanBot>()) continue;
    const auto wireViewResult = protocol::wireView(sim::buildPlayerView(ctx, world, i));
    const auto snapshot = wireViewResult->snapshot;
    const auto events = wireViewResult->events;
    if (opts->onView.has()) (*opts->onView)(i, snapshot, events);
  }
}

/**
 * Accepts a command for a seat into the current window, after the protocol check. Returns the window it was
 * stamped with and its sequence number in the core.
 */
SubmitResult LiveMatch::submit(double seat, base::Json raw) {
  if (!running || world->winner != sim::WINNER_NONE) {
    stats->refused++;
    return base::make<SubmitResultFalse>(
        {.ok = false, .code = ended || world->winner != sim::WINNER_NONE ? SubmitResultFalseCode::matchOver : SubmitResultFalseCode::notRunning});
  }
  if (seat < 0 || seat >= ctx->seats) {
    stats->refused++;
    return base::make<SubmitResultFalse>({.ok = false, .code = SubmitResultFalseCode::notSeated});
  }
  // Commands are checked again here, whatever their origin (human, bot): the core must only ever see clean data.
  const auto checked = protocol::validateCommand(raw);
  if (!checked.ok) {
    stats->refused++;
    return base::make<SubmitResultFalse>({.ok = false, .code = SubmitResultFalseCode::badCommand});
  }
  if (perWindow[seat] >= MAX_COMMANDS_PER_WINDOW) {
    stats->refused++;
    return base::make<SubmitResultFalse>({.ok = false, .code = SubmitResultFalseCode::rateLimited});
  }
  const auto env = sim::submitCommand(ctx, world, seat, base::toJson(*checked.value));
  if (!env) {
    // Cannot happen after the checks above; refuse rather than let the log and the world drift apart.
    stats->refused++;
    return base::make<SubmitResultFalse>({.ok = false, .code = SubmitResultFalseCode::badCommand});
  }
  perWindow.set(seat, perWindow[seat] + 1);
  stats->commands++;
  if (entry) {
    if (!entry->c.has()) entry->c = base::Array<std::tuple<double, double, sim::Command>>{};
    entry->c->push({env->seat, env->seq, env->cmd});
  }
  return base::make<SubmitResultTrue>({.ok = true, .window = env->window, .seq = env->seq});
}

/** Ends the match early (room closed). Completes the current window so that the log replays to the same state. */
void LiveMatch::stop() {
  if (ended) return;
  clearTimer();
  if (running) {
    do sim::step(ctx, world);
    while (world->winner == sim::WINNER_NONE && !sim::atWindowBoundary(ctx, world));
  }
  finish(world->winner == sim::WINNER_NONE, false);
}

/** Advances the match by `ticks` ticks right now, ignoring the clock (tests). */
void LiveMatch::advance(double ticks) {
  for (double i = 0; i < ticks && running; i++) tick();
}

void LiveMatch::schedule() {
  if (!running) return;
  timer = clock->setTimeout([self = base::self(this)] { self->loop(); }, base::max(0, nextAt - clock->now()));
}

void LiveMatch::clearTimer() {
  if (timer != nullptr) clock->clearTimeout(timer);
  timer = nullptr;
}

void LiveMatch::loop() {
  timer = nullptr;
  if (!running) return;
  const double now = clock->now();
  double steps = 0;
  try {
    while (running && now >= nextAt && steps < maxCatchUp) {
      tick();
      nextAt += tickMs;
      steps++;
    }
  } catch (const std::exception& err) {
    // A fault in the core or a bot must not take the process down with it: this match ends, the server lives.
    if (opts->onError.has()) (*opts->onError)(base::Json(std::string(err.what())));
    finish(true, false);
    return;
  }
  // Far behind (a stalled process): drop the backlog. A burst of catch-up ticks would only make it worse.
  if (now - nextAt > 250) {
    nextAt = now + tickMs;
    stats->lateResets++;
  }
  schedule();
}

void LiveMatch::tick() {
  sim::step(ctx, world);
  if (world->winner != sim::WINNER_NONE) {
    finish(false, true);
    return;
  }
  if (sim::atWindowBoundary(ctx, world)) boundary();
}

/** `toHumans` false: the humans have this window's view already (the start, see showStart). */
void LiveMatch::boundary(bool toHumans) {
  const double started = base::nowMs();
  const auto ctx = this->ctx;
  const auto world = this->world;
  if (entry && log) log->window(*entry);
  entry = base::make<league::LogWindow>({.w = sim::currentWindow(ctx, world), .h = sim::hashWorld(world)});
  perWindow.fill(0);
  stats->windows++;
  for (double seat = 0; seat < ctx->seats; seat++) {
    const auto bot = bots[seat];
    if (!bot && !toHumans) continue;
    const auto wireViewResult = protocol::wireView(sim::buildPlayerView(ctx, world, seat));
    const auto snapshot = wireViewResult->snapshot;
    const auto events = wireViewResult->events;
    if (bot) {
      runBot(seat, *bot, snapshot, events);
    } else {
      if (opts->onView.has()) (*opts->onView)(seat, snapshot, events);
    }
  }
  if (opts->onBoundary.has()) (*opts->onBoundary)(base::self(this));
  const double ms = base::nowMs() - started;
  stats->boundaryMsTotal += ms;
  if (ms > stats->boundaryMsMax) stats->boundaryMsMax = ms;
}

/** A bot gets exactly what a remote client reconstructs from its messages, and its commands take the same path. */
void LiveMatch::runBot(double seat, base::Ref<bots::Bot> bot, protocol::Snapshot snapshot, base::Array<sim::ViewEvent> events) {
  base::Json cmds;
  try {
    cmds = base::toJson(bot->onWindow(protocol::toPlayerView(snapshot, events)));
  } catch (const std::exception& err) {
    bots.set(seat, base::none);
    if (opts->onBotError.has()) (*opts->onBotError)(seat, base::Json(std::string(err.what())));
    return;
  }
  if (!cmds.isArray()) return;
  for (const auto& cmd : cmds.asArray()) submit(seat, cmd);
}

void LiveMatch::finish(bool aborted, bool sendFinalViews) {
  if (ended) return;
  ended = true;
  this->aborted = aborted;
  running = false;
  clearTimer();
  if (entry && log) log->window(*entry);
  entry = base::none;
  if (log) {
    const auto h = sim::hashWorld(world);
    const auto winner = winnerName();
    log->end(base::make<league::LogEnd>({.type = "end",
                                         .tick = world->tick,
                                         .h = h,
                                         .winner = winner.has() ? base::Null<std::string>(base::str(*winner)) : base::none,
                                         .aborted = aborted}));
  }
  if (sendFinalViews) {
    // The match ended inside a window: humans get one last view with the end of the match in it.
    for (double seat = 0; seat < ctx->seats; seat++) {
      if (bots[seat] || seats[seat].is<SeatPlanBot>()) continue;
      const auto wireViewResult = protocol::wireView(sim::buildPlayerView(ctx, world, seat));
      const auto snapshot = wireViewResult->snapshot;
      const auto events = wireViewResult->events;
      if (opts->onView.has()) (*opts->onView)(seat, snapshot, events);
    }
  }
  if (opts->onEnd.has()) (*opts->onEnd)(base::self(this));
}

}  // namespace cl::server
