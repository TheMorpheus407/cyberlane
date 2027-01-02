// Runs one match in-process with bots, as fast as the machine allows. The bots sit behind the same filter a
// remote client would: they receive `buildPlayerView` in the order of the wire and nothing else, and they answer with
// commands.
#include "league/match.h"

#include "base/host.h"
#include "bots/bots/builder.h"
#include "bots/index.h"
#include "sim/systems/commands.h"
#include "sim/systems/economy.h"
#include "sim/systems/events.h"
#include "sim/systems/hashState.h"
#include "sim/systems/step.h"
#include "sim/view/view.h"
#include "sim/world/world.h"

namespace cl::league {

static base::Ref<ObjectiveSummary> emptyObjectives();
static void collectObjectives(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world, base::Ref<ObjectiveSummary> into);
static void collectStructureEvents(base::Ref<sim::MatchContext> ctx, base::Array<sim::SimEvent> events, base::Array<base::Ref<StructureEvent>> into);
template <class T>
static T structuredCloneJson(T value);

static base::Ref<ObjectiveSummary> emptyObjectives() {
  return base::make<ObjectiveSummary>({.camps = {0, 0},
                                       .buffs = {0, 0},
                                       .steals = {0, 0},
                                       .relayCaptures = {0, 0},
                                       .relaySeconds = {0, 0},
                                       .relayCredits = {0, 0},
                                       .wreckers = {0, 0},
                                       .events = {},
                                       .leadByMinute = {}});
}

/** Reads the objective events of a window into the summary. Called at every window boundary. */
static void collectObjectives(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world, base::Ref<ObjectiveSummary> into) {
  const auto lead = [&](double team) {
    return sim::teamEarned(world, team) - sim::teamEarned(world, 1 - team);
  };
  for (const auto& ev : world->events) {
    if (const auto camp = ev.tryAs<sim::SimEventCamp>(); camp && camp->seat >= 0) {
      into->camps.set(world->players[camp->seat]->team, into->camps[world->players[camp->seat]->team] + 1);
    } else if (const auto pickup = ev.tryAs<sim::SimEventPickup>()) {
      const double team = world->players[pickup->seat]->team;
      into->buffs.set(team, into->buffs[team] + 1);
      if (pickup->originTeam >= 0 && pickup->originTeam != team) {
        into->steals.set(team, into->steals[team] + 1);
        into->events.push(base::make<ObjectiveEvent>(
            {.kind = ObjectiveEventKind::steal, .team = team, .tick = pickup->tick, .lead = lead(team), .detail = pickup->buff}));
      }
    } else if (const auto objective = ev.tryAs<sim::SimEventObjective>(); objective && objective->change == sim::ObjectiveChange::captured) {
      into->relayCaptures.set(objective->team, into->relayCaptures[objective->team] + 1);
      into->events.push(base::make<ObjectiveEvent>(
          {.kind = ObjectiveEventKind::relay, .team = objective->team, .tick = objective->tick, .lead = lead(objective->team), .detail = ""}));
    } else if (objective && objective->change == sim::ObjectiveChange::taken) {
      into->wreckers.set(objective->team, into->wreckers[objective->team] + 1);
      into->events.push(base::make<ObjectiveEvent>({.kind = ObjectiveEventKind::wrecker,
                                                    .team = objective->team,
                                                    .tick = objective->tick,
                                                    .lead = lead(objective->team),
                                                    .detail = ctx->laneIds.get(objective->lane).orElse("")}));
    }
  }
  if (world->relay->owner >= 0)
    into->relaySeconds.set(world->relay->owner, into->relaySeconds[world->relay->owner] + ctx->windowTicks / ctx->rules->tickRate);
  const double minute = 60 * ctx->rules->tickRate;
  while (world->tick >= (into->leadByMinute.length() + 1) * minute) into->leadByMinute.push(lead(0));
}

std::string formatTime(double ticks, double tickRate) {
  const double seconds = base::floor(ticks / tickRate);
  const double m = base::floor(seconds / 60);
  const double s = base::mod(seconds, 60);
  return base::cat(m, ":", s < 10 ? "0" : "", s);
}

base::Null<std::string> winnerName(base::Ref<sim::World> world) {
  if (world->winner == sim::WINNER_NONE) return base::none;
  return world->winner == sim::WINNER_DRAW ? "draw" : base::str(sim::teamName(world->winner));
}

static void collectStructureEvents(base::Ref<sim::MatchContext> ctx, base::Array<sim::SimEvent> events, base::Array<base::Ref<StructureEvent>> into) {
  for (const auto& ev : events) {
    const auto structure = ev.tryAs<sim::SimEventStructure>();
    if (!structure) continue;
    into.push(base::make<StructureEvent>({.structure = structure->mapId,
                                          .change = base::str(structure->change),
                                          .tick = structure->tick,
                                          .time = formatTime(structure->tick, ctx->rules->tickRate)}));
  }
}

base::Ref<sim::PlayerView> botView(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world, double seat) {
  const auto view = sim::buildPlayerView(ctx, world, seat);
  view->entities.sort([](base::Ref<sim::EntityView> a, base::Ref<sim::EntityView> b) { return a->id - b->id; });
  return view;
}

base::Ref<MatchResult> runMatch(base::Ref<MatchContent> content, base::Ref<MatchOptions> options) {
  const auto ctx = sim::createContext(content->map, content->balance, content->mode, content->pricing);
  const auto world = sim::createWorld(ctx, options->seed);
  const auto roster = options->roster.has()        ? *options->roster
                      : content->mode->defaultBots ? content->mode->defaultBots->map([&](base::Ref<sim::ModeDataDefaultBots> spec) {
                          return base::make<BotSpec>({.type = spec->type, .lane = spec->lane});
                        })
                                                   : base::Array<base::Ref<BotSpec>>{};
  const auto rosterB = options->rosterB.orElse(roster);
  if (roster.length() != ctx->teamSize || rosterB.length() != ctx->teamSize) {
    throw base::Error(base::cat("roster needs ", ctx->teamSize, " bots per team, got ", roster.length(),
                                options->rosterB ? base::cat(" and ", rosterB.length()) : ""));
  }
  const auto specOf = [&](double seat) {
    return (seat < ctx->teamSize ? roster : rosterB)[base::mod(seat, ctx->teamSize)];
  };
  const base::Array<base::Ref<bots::Bot>> bots;
  const auto casts = base::Array<double>::filled(ctx->seats, 0);
  const auto sampleTicks = options->sampleMinutes.orElse({}).map([&](double m) { return base::round(m * 60 * ctx->rules->tickRate); });
  const base::Array<base::Ref<PriceSample>> priceSamples;
  for (double seat = 0; seat < ctx->seats; seat++) {
    const auto spec = specOf(seat);
    const auto init = base::make<bots::BotInit>({
        .seat = seat,
        .team = sim::teamName(world->players[seat]->team),
        .slot = world->players[seat]->slot,
        .teamSize = ctx->teamSize,
        .seed = options->seed,
        .tickRate = ctx->rules->tickRate,
        .windowTicks = ctx->windowTicks,
        // Each bot gets its own copy of the public content, so that no bot can change what another one reads.
        .map = structuredCloneJson(content->map),
        .balance = structuredCloneJson(ctx->balance),
        .mode = structuredCloneJson(content->mode),
        .pricing = structuredCloneJson(content->pricing),
        .lane = spec->lane,
    });
    // A custom factory sees every seat (script packages take their build as a parameter); without one a seat
    // with a build of its own is played by the TypeScript build bot.
    bots.push(options->createBot ? (*options->createBot)(spec, init)
              : spec->build      ? bots::createBuildBot(structuredCloneJson(*spec->build))(init)
                                 : bots::createBot(spec->type, init));
  }
  const base::Null<base::Ref<TelemetryCollector>> telemetry =
      options->telemetry.orElse(false) ? createTelemetry(ctx, world) : base::Null<base::Ref<TelemetryCollector>>{};
  const base::Null<base::Ref<MatchObserver>> observer = options->observe ? (*options->observe)(ctx, world) : base::Null<base::Ref<MatchObserver>>{};
  const bool keepLog = options->keepLog.orElse(true);
  const double maxTicks = base::round(options->maxMinutes.orElse(90) * 60 * ctx->rules->tickRate);
  const auto log = base::make<MatchLog>({
      .header = base::JsonObject{{"type", "header"},
                                 {"format", LOG_FORMAT},
                                 {"map", content->mapId},
                                 {"mode", content->modeId},
                                 {"seed", options->seed},
                                 {"tickRate", ctx->rules->tickRate},
                                 {"windowTicks", ctx->windowTicks},
                                 {"content", base::toJson(content->fingerprint)}},
      .windows = {},
      .end = base::toJson(base::make<LogEnd>({.type = "end", .tick = 0, .h = "", .winner = base::none, .aborted = false})),
  });
  const base::Array<base::Ref<StructureEvent>> structures;
  const auto objectives = emptyObjectives();
  double commands = 0;
  const double started = base::nowMs();
  while (world->winner == sim::WINNER_NONE && world->tick < maxTicks) {
    // Window boundary: the events of the window that just ended are complete, the state is hashed, and every bot
    // answers the snapshot. Its commands take effect at the next boundary.
    collectStructureEvents(ctx, world->events, structures);
    collectObjectives(ctx, world, objectives);
    for (const auto& ev : world->events)
      if (const auto cast = ev.tryAs<sim::SimEventCast>()) casts.set(cast->seat, casts[cast->seat] + 1);
    while (priceSamples.length() < sampleTicks.length() && world->tick >= sampleTicks[priceSamples.length()]) {
      priceSamples.push(base::make<PriceSample>({.minute = (*options->sampleMinutes)[priceSamples.length()],
                                                 .prices = world->players.map([&](base::Ref<sim::Player> p) { return p->price; })}));
    }
    if (telemetry) telemetry->window(world);
    if (observer) observer->window(world);
    const std::string hash = keepLog ? sim::hashWorld(world) : "";
    const base::Array<base::Ref<sim::CommandEnvelope>> envelopes;
    for (double seat = 0; seat < ctx->seats; seat++) {
      const auto cmds = bots[seat]->onWindow(botView(ctx, world, seat));
      for (const auto& cmd : cmds) {
        const auto env = sim::submitCommand(ctx, world, seat, base::toJson(cmd));
        if (env) envelopes.push(*env);
      }
    }
    commands += envelopes.length();
    if (keepLog) log->windows.push(base::toJson(logWindow(base::floor(world->tick / ctx->windowTicks), hash, envelopes)));
    for (double i = 0; i < ctx->windowTicks && world->winner == sim::WINNER_NONE; i++) {
      sim::step(ctx, world);
      if (telemetry) telemetry->tick(world);
      if (observer) observer->tick(world);
    }
  }
  const double wallSeconds = (base::nowMs() - started) / (1e9 / 1e6);
  // The events of the last window were not picked up by a boundary any more.
  if (telemetry) telemetry->window(world);
  if (observer) observer->window(world);
  collectStructureEvents(ctx, world->events, structures);
  collectObjectives(ctx, world, objectives);
  for (const auto& p : world->players) objectives->relayCredits.set(p->team, objectives->relayCredits[p->team] + p->relayCredits);
  for (const auto& ev : world->events)
    if (const auto cast = ev.tryAs<sim::SimEventCast>()) casts.set(cast->seat, casts[cast->seat] + 1);
  const bool finished = world->winner != sim::WINNER_NONE;
  const double endTick = finished ? world->endTick + 1 : world->tick;
  const auto finalHash = sim::hashWorld(world);
  log->end =
      base::toJson(base::make<LogEnd>({.type = "end", .tick = world->tick, .h = finalHash, .winner = winnerName(world), .aborted = !finished}));
  const auto summary = base::make<MatchSummary>({
      .map = content->mapId,
      .mode = content->modeId,
      .seed = options->seed,
      .finished = finished,
      .aborted = !finished,
      .winner = winnerName(world),
      .durationTicks = endTick,
      .durationSeconds = endTick / ctx->rules->tickRate,
      .duration = formatTime(endTick, ctx->rules->tickRate),
      .players = world->players.map([&](base::Ref<sim::Player> p) {
        return base::make<PlayerSummary>({
            .seat = p->seat,
            .team = base::str(sim::teamName(p->team)),
            .bot = specOf(p->seat)->type,
            .lane = specOf(p->seat)->lane,
            .credits = p->credits,
            .creditsEarned = p->earned,
            .creditsSpent = p->spent,
            .kills = p->kills,
            .deaths = p->deaths,
            .assists = p->assists,
            .lastHits = p->lastHits,
            .denies = p->denies,
            .campKills = p->campKills,
            .build = p->build->augments.clone(),
            .programs = p->build->programs.map([&](base::Ref<sim::ProgramDef> d) { return d->id; }),
            .buildPrice = p->price,
            .casts = casts[p->seat],
        });
      }),
      .structures = structures,
      .windows = log->windows.length(),
      .commands = commands,
      .finalHash = finalHash,
      .wallSeconds = wallSeconds,
      .gameMinutesPerSecond = wallSeconds > 0 ? endTick / ctx->rules->tickRate / 60 / wallSeconds : 0,
      .priceSamples = priceSamples,
      .objectives = objectives,
  });
  if (telemetry) {
    summary->telemetry = telemetry->result();
    summary->teamTelemetry = telemetry->teams();
  }
  return base::make<MatchResult>({.log = log, .summary = summary});
}

template <class T>
static T structuredCloneJson(T value) {
  return base::deepClone(value);
}

std::string formatSummary(base::Ref<MatchSummary> s) {
  const base::Array<std::string> lines;
  const std::string result = s->finished ? base::cat("winner ", s->winner.orElse("null")) : "ABORTED by the safety limit (failed run)";
  lines.push(base::cat(s->map, " ", s->mode, " seed ", s->seed, ": ", result, ", match time ", s->duration));
  lines.push(base::cat("  ", s->windows, " windows, ", s->commands, " commands, final hash ", s->finalHash));
  lines.push(base::cat("  speed ", base::toFixed(s->gameMinutesPerSecond, 1), " game minutes per second (", base::toFixed(s->wallSeconds, 2), " s)"));
  lines.push("  seat team bot      lane    credits earned  spent   K  D  A  last hits denies camps build");
  for (const auto& p : s->players) {
    const auto augments = p->build.keys()
                              .filter([&](std::string k) { return p->build[k] > 0; })
                              .map([&](std::string k) { return base::cat(k, " ", p->build[k]); })
                              .join(", ");
    const auto programs = p->programs.length() > 0 ? base::cat("; Programs ", p->programs.join(", "), " (", p->casts, " casts)") : "";
    const auto build = base::cat(augments, programs, "; P(E) ", p->buildPrice);
    lines.push("  " +
               base::Array<std::string>{
                   base::padStart(base::str(p->seat), 4),
                   base::padEnd(p->team, 4),
                   base::padEnd(p->bot, 8),
                   base::padEnd(p->lane, 7),
                   base::padStart(base::str(p->credits), 7),
                   base::padStart(base::str(p->creditsEarned), 6),
                   base::padStart(base::str(p->creditsSpent), 6),
                   base::padStart(base::str(p->kills), 3),
                   base::padStart(base::str(p->deaths), 2),
                   base::padStart(base::str(p->assists), 2),
                   base::padStart(base::str(p->lastHits), 10),
                   base::padStart(base::str(p->denies), 6),
                   base::padStart(base::str(p->campKills), 5),
                   build,
               }
                   .join(" "));
  }
  lines.push("  structures:");
  if (s->structures.length() == 0) lines.push("    none");
  for (const auto& e : s->structures) lines.push(base::cat("    ", base::padStart(e->time, 6), "  ", base::padEnd(e->structure, 16), " ", e->change));
  const auto o = s->objectives;
  const auto pair = [&](base::Array<double> v) {
    return base::cat(base::round(v[0]), ":", base::round(v[1]));
  };
  lines.push(base::cat("  objectives (A:B): camps ", pair(o->camps), ", buffs collected ", pair(o->buffs), " (stolen ", pair(o->steals),
                       "), Relay captures ", pair(o->relayCaptures), ", held ", pair(o->relaySeconds), " s, paid ", pair(o->relayCredits),
                       ", Wreckers ", pair(o->wreckers)));
  const double tickRate = s->durationSeconds > 0 ? s->durationTicks / s->durationSeconds : 30;
  for (const auto& e : o->events) {
    lines.push(base::cat("    ", base::padStart(formatTime(e->tick, tickRate), 6), "  ", base::padEnd(base::str(e->kind), 8), " team ",
                         e->team == 0 ? "A" : "B", !e->detail.empty() ? " (" + e->detail + ")" : "", ", Credit lead ", e->lead >= 0 ? "+" : "",
                         e->lead));
  }
  return lines.join("\n");
}

}  // namespace cl::league
