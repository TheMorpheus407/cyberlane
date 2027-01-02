// Runs one match in-process with bots, as fast as the machine allows. The bots sit behind the same filter a
// remote client would: they receive `buildPlayerView` and nothing else, and they answer with commands.
#pragma once

#include <string>

#include "base/base.h"
#include "bots/api.h"
#include "bots/builds.h"
#include "league/content.h"
#include "league/log.h"
#include "league/telemetry.h"
#include "sim/context.h"
#include "sim/types.h"

namespace cl::league {

struct BotSpec {
  /** A bot of @cyberlane/botclient by name, or "lua:<package>" for a script package (see scripts.ts). */
  std::string type;
  std::string lane;
  /** A build that is not in the register (the league's search): the bot plays it; `type` is then only a label. */
  base::Opt<base::Ref<bots::BuildSpec>> build = base::none;
  /** Script packages only: the role to play, "lane" (default) or "jungle". */
  base::Opt<std::string> role = base::none;
};
CL_FIELDS(BotSpec, type, lane, build, role);

/** An observer of the match loop: `tick` after every step, `window` at every boundary before the events are cleared, and once at the end. */
class MatchObserver {
 public:
  virtual ~MatchObserver() = default;
  virtual void tick(base::Ref<sim::World> world) = 0;
  virtual void window(base::Ref<sim::World> world) = 0;
};

struct MatchOptions {
  double seed;
  /** One entry per seat of a team; both teams use the same roster unless `rosterB` is given. Defaults to the mode's roster. */
  base::Opt<base::Array<base::Ref<BotSpec>>> roster = base::none;
  /** Roster of team B, if it differs from team A's. */
  base::Opt<base::Array<base::Ref<BotSpec>>> rosterB = base::none;
  /** Safety limit in minutes of match time. Reaching it counts as a failed run. */
  base::Opt<double> maxMinutes = base::none;
  /** Match times in minutes at which every player's build price is noted (for the build comparison). */
  base::Opt<base::Array<double>> sampleMinutes = base::none;
  /** Count what every player did (hits, last hits, metres, damage by class); see telemetry.ts. */
  base::Opt<bool> telemetry = base::none;
  /** Keep the command log. Off, the log holds only its header and end: the league's search needs no replays. */
  base::Opt<bool> keepLog = base::none;
  /** Watches the match loop beside the telemetry (feel.ts): made once the world exists, called like `telemetry`. */
  base::Opt<base::Fn<base::Ref<MatchObserver>(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world)>> observe = base::none;
  /** Makes the bot of a seat. Default: the bots of @cyberlane/botclient by type. Script packages come in here. */
  base::Opt<base::Fn<base::Ref<bots::Bot>(base::Ref<BotSpec> spec, base::Ref<bots::BotInit> init)>> createBot = base::none;
};
CL_FIELDS(MatchOptions, seed, roster, rosterB, maxMinutes, sampleMinutes, telemetry, keepLog, observe, createBot);

/** Build prices of all seats at one moment of the match: P(E) of the equipped build, in Credits. */
struct PriceSample {
  double minute;
  base::Array<double> prices;
};
CL_FIELDS(PriceSample, minute, prices);

struct PlayerSummary {
  double seat;
  std::string team;
  std::string bot;
  std::string lane;
  double credits;
  double creditsEarned;
  double creditsSpent;
  double kills;
  double deaths;
  double assists;
  double lastHits;
  double denies;
  double campKills;
  base::Record<double> build;
  /** Ids of the Programs in the final build, and P(E) of that build. */
  base::Array<std::string> programs;
  double buildPrice;
  /** Casts the player made. */
  double casts;
};
CL_FIELDS(PlayerSummary, seat, team, bot, lane, credits, creditsEarned, creditsSpent, kills, deaths, assists, lastHits, denies, campKills, build,
          programs, buildPrice, casts);

struct StructureEvent {
  std::string structure;
  std::string change;
  double tick;
  std::string time;
};
CL_FIELDS(StructureEvent, structure, change, tick, time);

CL_ENUM(ObjectiveEventKind, camp, buff, steal, relay, wrecker);

/** One neutral objective that a team got (M5), with the Credit lead it had at that moment. */
struct ObjectiveEvent {
  /** camp: a camp cleared. buff: a pickup collected. steal: a pickup collected that the other team had made. relay, wrecker: taken. */
  ObjectiveEventKind kind;
  /** 0 or 1. */
  double team;
  double tick;
  /** Credits earned by that team minus Credits earned by the other, when it happened. */
  double lead;
  /** Buff name, or the lane of the Wrecker's mech. */
  std::string detail;
};
CL_FIELDS(ObjectiveEvent, kind, team, tick, lead, detail);

/** What the teams did with the neutral objectives (M5). Index 0 is team A, 1 is team B. */
struct ObjectiveSummary {
  base::Array<double> camps;
  base::Array<double> buffs;
  base::Array<double> steals;
  base::Array<double> relayCaptures;
  /** Seconds each team held the Relay, and the Credits it paid the team. */
  base::Array<double> relaySeconds;
  base::Array<double> relayCredits;
  base::Array<double> wreckers;
  /** Relay and Wrecker takes and steals in order; camps and plain pickups are only counted. */
  base::Array<base::Ref<ObjectiveEvent>> events;
  /** Credits earned by team A minus team B at every full minute of the match. */
  base::Array<double> leadByMinute;
};
CL_FIELDS(ObjectiveSummary, camps, buffs, steals, relayCaptures, relaySeconds, relayCredits, wreckers, events, leadByMinute);

struct MatchSummary {
  std::string map;
  std::string mode;
  double seed;
  /** True if a Core was destroyed. False means the safety limit stopped the match: a failed run. */
  bool finished;
  bool aborted;
  base::Null<std::string> winner;
  double durationTicks;
  double durationSeconds;
  std::string duration;
  base::Array<base::Ref<PlayerSummary>> players;
  base::Array<base::Ref<StructureEvent>> structures;
  double windows;
  double commands;
  std::string finalHash;
  /** Wall-clock time of the simulation loop including the bots, and the resulting speed. */
  double wallSeconds;
  double gameMinutesPerSecond;
  /** Build prices at the requested match times (only those the match reached). */
  base::Array<base::Ref<PriceSample>> priceSamples;
  /** Per seat, if the match was run with `telemetry`. */
  base::Opt<base::Array<base::Ref<SeatTelemetry>>> telemetry = base::none;
  /** Per team, with `telemetry`: where damage to structures and Drones came from, and who stood at structures. */
  base::Opt<base::Array<base::Ref<TeamTelemetry>>> teamTelemetry = base::none;
  /** Neutral objectives (M5): who got what, when, and with which lead. */
  base::Ref<ObjectiveSummary> objectives;
};
CL_FIELDS(MatchSummary, map, mode, seed, finished, aborted, winner, durationTicks, durationSeconds, duration, players, structures, windows, commands,
          finalHash, wallSeconds, gameMinutesPerSecond, priceSamples, telemetry, teamTelemetry, objectives);

struct MatchResult {
  base::Ref<MatchLog> log;
  base::Ref<MatchSummary> summary;
};
CL_FIELDS(MatchResult, log, summary);

std::string formatTime(double ticks, double tickRate);
base::Null<std::string> winnerName(base::Ref<sim::World> world);
/**
 * What a bot or a script of the league is handed: a seat's view with its entities by handle, as protocol::wireView sends
 * them. In the order of creation an Operative always stands before its illusions, which a script here could read and a
 * script on a server cannot.
 */
base::Ref<sim::PlayerView> botView(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world, double seat);

base::Ref<MatchResult> runMatch(base::Ref<MatchContent> content, base::Ref<MatchOptions> options);
std::string formatSummary(base::Ref<MatchSummary> s);

}  // namespace cl::league
