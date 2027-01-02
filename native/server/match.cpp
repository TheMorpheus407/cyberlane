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
#include "sim/world/world.h"

namespace cl::server {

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

LiveMatch::LiveMatch(base::Ref<LiveMatchOptions> opts) {
  this->opts = opts;
  clock = opts->clock.has() ? *opts->clock : REAL_CLOCK();
  content = opts->content;
  seed = opts->seed;
  const auto basis = opts->basis.has() ? *opts->basis : createMatchBasis(content);
  if (basis->content != content) throw base::Error("match: the basis belongs to other content");
  ctx = basis->ctx;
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
                                                            .map = basis->map,
                                                            .balance = basis->balance,
                                                            .mode = basis->mode,
                                                            .pricing = basis->pricing,
                                                            .lane = plan.as<SeatPlanBot>()->lane,
                                                            .preview = basis->preview,
                                                        }));
  });
  const double tickRate = base::truthyOr(ctx->rules->tickRate, TICK_RATE_FALLBACK);
  const double speed = opts->speed.orElse(1);
  tickMs = 1000 / (tickRate * speed);
  maxCatchUp = base::max(4, base::ceil(speed * 2));
}

/** The command log and its header; what keeps it from being written is in logError. */
void LiveMatch::openLog() {
  if (!opts->logFile.has() || !opts->logFile->has() || (**opts->logFile).empty()) return;
  const auto fingerprint = content->fingerprint;
  log = base::create<MatchLogWriter>(
      **opts->logFile,
      base::make<league::LogHeader>({
          .type = "header",
          .format = league::LOG_FORMAT,
          .map = content->mapId,
          .mode = content->modeId,
          .seed = seed,
          .tickRate = ctx->rules->tickRate,
          .windowTicks = ctx->windowTicks,
          .content = base::make<league::LogHeaderContent>(
              {.map = fingerprint->map, .balance = fingerprint->balance, .mode = fingerprint->mode, .pricing = fingerprint->pricing}),
      }),
      opts->logStore.has() ? base::Null<base::Ref<MatchLogStore>>(*opts->logStore) : base::none);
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
  openLog();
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
  auto views = this->views();
  for (double i = 0; i < ctx->seats; i++) {
    if ((seat.has() && i != *seat) || seats[i].is<SeatPlanBot>()) continue;
    sendView(i, views);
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
      if (now - nextAt > tickMs) stats->lateTicks++;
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
    stats->lateTicks += base::floor((now - nextAt) / tickMs);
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
  // Only the log has a use for the hash of the world, which costs more than the views of a seat.
  if (log) {
    if (entry) log->window(*entry);
    entry = base::make<league::LogWindow>({.w = sim::currentWindow(ctx, world), .h = sim::hashWorld(world)});
  }
  perWindow.fill(0);
  stats->windows++;
  auto views = this->views();
  for (double seat = 0; toHumans && opts->onView.has() && seat < ctx->seats; seat++) {
    if (seats[seat].is<SeatPlanHuman>()) views.prepare(seat);
  }
  for (double seat = 0; seat < ctx->seats; seat++) {
    const auto bot = bots[seat];
    if (!bot && !toHumans) continue;
    if (bot) {
      runBot(seat, *bot, views.forBot(seat));
    } else {
      sendView(seat, views);
    }
  }
  if (opts->onBoundary.has()) (*opts->onBoundary)(base::self(this));
  const double ms = base::nowMs() - started;
  stats->boundaryMsTotal += ms;
  if (ms > stats->boundaryMsMax) stats->boundaryMsMax = ms;
}

/** A bot gets exactly what a remote client reconstructs from its messages, and its commands take the same path. */
void LiveMatch::runBot(double seat, base::Ref<bots::Bot> bot, base::Ref<sim::PlayerView> view) {
  base::Json cmds;
  try {
    cmds = base::toJson(bot->onWindow(view));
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
    auto views = this->views();
    for (double seat = 0; seat < ctx->seats; seat++) {
      if (bots[seat] || seats[seat].is<SeatPlanBot>()) continue;
      sendView(seat, views);
    }
  }
  if (opts->onEnd.has()) (*opts->onEnd)(base::self(this));
}

protocol::WindowViews LiveMatch::views() {
  return {ctx, world, definitions};
}

void LiveMatch::sendView(double seat, protocol::WindowViews& views) {
  if (!opts->onView.has()) return;
  const auto wire = views.wire(seat);
  (*opts->onView)(seat, wire->snapshot, wire->events);
}

}  // namespace cl::server
