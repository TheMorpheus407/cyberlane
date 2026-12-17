// npm run batch -- --map district --mode 4v4 --seeds 1-10 [--min 15 --max 35] [--verify]
// Plays one match per seed and prints a table. --verify plays every log again and compares all hashes.
// Exit code: 0 every match ended inside the target range, 2 otherwise, 1 error.
#include "league/cli/batch.h"

#include "base/host.h"
#include "league/args.h"
#include "league/content.h"
#include "league/match.h"
#include "league/replay.h"
#include "sim/content/data.h"

namespace cl::league {

static base::Opt<base::Array<base::Ref<BotSpec>>> rosterOf(base::Array<base::Ref<BotSpec>> defaults, base::Opt<std::string> spec);

static base::Opt<base::Array<base::Ref<BotSpec>>> rosterOf(base::Array<base::Ref<BotSpec>> defaults, base::Opt<std::string> spec) {
  if (spec == base::none) return base::none;
  const auto types = base::split(*spec, ",");
  return defaults.map(
      [&](base::Ref<BotSpec> d, double i) { return base::make<BotSpec>({.type = types[base::mod(i, types.length())], .lane = d->lane}); });
}

double batchMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const auto mapId = args->options.get("map").orElse("district");
  const auto modeId = args->options.get("mode").orElse(mapId == "district" ? "4v4" : "1v1");
  const auto seeds = seedList(args->options.get("seeds").orElse("1-10"));
  const double minMinutes = intOption(args, "min", mapId == "district" ? 15 : 8);
  const double maxMinutes = intOption(args, "max", mapId == "district" ? 35 : 20);
  const bool verify = args->options.has("verify");
  const auto content = loadContent(mapId, modeId);
  // --a and --b name the bots of each team, one per seat (or one for all seats), on the lanes of the mode's
  // default roster: --a poke,burst,onhit,tank --b assassin,zone,dodger,augments
  const auto roster = rosterOf(content->mode->defaultBots.orElse({}).map(
                                   [&](base::Ref<sim::ModeDataDefaultBots> d) { return base::make<BotSpec>({.type = d->type, .lane = d->lane}); }),
                               args->options.get("a"));
  const auto rosterB = rosterOf(content->mode->defaultBots.orElse({}).map(
                                    [&](base::Ref<sim::ModeDataDefaultBots> d) { return base::make<BotSpec>({.type = d->type, .lane = d->lane}); }),
                                args->options.get("b"));
  double bad = 0;
  double gameSeconds = 0;
  double wallSeconds = 0;
  base::consoleLog(base::cat(mapId, " ", modeId, ", target ", minMinutes, " to ", maxMinutes, " minutes"));
  if (roster || rosterB) {
    base::consoleLog(base::cat("team A: ",
                               (roster ? *roster : content->mode->defaultBots.orElse({}).map([&](base::Ref<sim::ModeDataDefaultBots> d) {
                                 return base::make<BotSpec>({.type = d->type, .lane = d->lane});
                               }))
                                   .map([&](base::Ref<BotSpec> b) { return b->type; })
                                   .join(", "),
                               "; team B: ",
                               (rosterB  ? *rosterB
                                : roster ? *roster
                                         : content->mode->defaultBots.orElse({}).map([&](base::Ref<sim::ModeDataDefaultBots> d) {
                                             return base::make<BotSpec>({.type = d->type, .lane = d->lane});
                                           }))
                                   .map([&](base::Ref<BotSpec> b) { return b->type; })
                                   .join(", ")));
  }
  base::consoleLog("seed  time   winner  kills A:B  nodes A:B  gates A:B  game min/s  notes");
  for (const auto& seed : seeds) {
    const auto runMatchResult = runMatch(content, base::make<MatchOptions>({.seed = seed, .roster = roster, .rosterB = rosterB}));
    const auto log = runMatchResult->log;
    const auto summary = runMatchResult->summary;
    gameSeconds += summary->durationSeconds;
    wallSeconds += summary->wallSeconds;
    const base::Array<std::string> notes = {};
    const double minutes = summary->durationSeconds / 60;
    if (!summary->finished)
      notes.push("ABORTED at the safety limit");
    else if (minutes < minMinutes)
      notes.push("shorter than target");
    else if (minutes > maxMinutes)
      notes.push("longer than target");
    if (summary->winner == "draw") notes.push("draw");
    if (verify) {
      const auto r = replayMatch(content, log);
      notes.push(r->ok ? "replay identical" : "REPLAY DIVERGED: " + r->problems.join("; "));
      if (!r->ok) bad++;
    }
    if (!summary->finished || minutes < minMinutes || minutes > maxMinutes) bad++;
    const auto sum = [&](std::string team, std::string key) {
      return summary->players.filter([&](base::Ref<PlayerSummary> p) { return p->team == team; })
          .reduce([&](double n, base::Ref<PlayerSummary> p) { return n + base::field<double>(p, key); }, 0.0);
    };
    // Structures a team has destroyed belong to the other team.
    const auto lost = [&](std::string team, std::string change) {
      return summary->structures
          .filter([&](base::Ref<StructureEvent> e) {
            return base::startsWith(e->structure, team + ".") && e->change == change && !base::endsWith(e->structure, ".core");
          })
          .length();
    };
    base::consoleLog(base::Array<std::string>{
        base::padStart(base::str(seed), 4),
        base::padStart(summary->duration, 6),
        base::padStart(summary->winner.orElse("-"), 7),
        base::padStart(base::cat(sum("A", "kills"), ":", sum("B", "kills")), 10),
        base::padStart(base::cat(lost("B", "destroyed"), ":", lost("A", "destroyed")), 10),
        base::padStart(base::cat(lost("B", "down"), ":", lost("A", "down")), 10),
        base::padStart(base::toFixed(summary->gameMinutesPerSecond, 1), 11),
        " " + notes.join(", "),
    }
                         .join(" "));
  }
  const double speed = wallSeconds > 0 ? gameSeconds / 60 / wallSeconds : 0;
  base::consoleLog(base::cat(seeds.length(), " matches, ", base::toFixed(gameSeconds / 60, 1), " game minutes in ", base::toFixed(wallSeconds, 1),
                             " s: ", base::toFixed(speed, 1), " game minutes per second (", base::toFixed(speed * 60, 0), " times real time)"));
  base::consoleLog(bad == 0 ? "all matches ended inside the target range"
                            : base::cat(bad, " of ", seeds.length(), " matches outside the target or failed"));
  return bad == 0 ? 0 : 2;
}

}  // namespace cl::league
