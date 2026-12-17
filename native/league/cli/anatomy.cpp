// node packages/league/src/cli/anatomy.ts --a <type> --b <type> [--map backstreet] [--seeds 1-10] [--in builds.json]
//
// Where a lead comes from: plays two bot types against each other (sides swapped) with telemetry and prints, per
// side and match, who dealt the damage to structures (basic attacks of Operatives, Programs, Drones), who killed
// the Drones, how long Drones and Operatives stood at enemy structures, last hits, Credits and deaths. Bot types
// are those of scripts.ts (--help there). Matches run one after the other in this process.
// Rule variants: CYBERLANE_BALANCE in the environment (see content.ts). Exit code: 0 done, 1 error.
#include "league/cli/anatomy.h"

#include "bots/builds.h"
#include "league/args.h"
#include "league/content.h"
#include "league/match.h"
#include "league/scripts.h"
#include "league/telemetry.h"

namespace cl::league {

namespace {
struct Side;
}

static base::Ref<Side> side();

namespace {

struct Side {
  double matches;
  double wins;
  base::Record<double> structure;
  base::Record<double> drone;
  base::Record<double> operative;
  double droneSeconds;
  double droneSecondsAtStructure;
  double operativeSecondsAtStructure;
  double operativeSecondsCovered;
  double lastHits;
  double earned;
  double deaths;
  double kills;
  double casts;
  double structuresTaken;
};
CL_FIELDS(Side, matches, wins, structure, drone, operative, droneSeconds, droneSecondsAtStructure, operativeSecondsAtStructure,
          operativeSecondsCovered, lastHits, earned, deaths, kills, casts, structuresTaken);

}  // namespace

static base::Ref<Side> side() {
  const auto zero = [&]() {
    const base::Record<double> result{};
    for (const auto& s : DAMAGE_SOURCES()) result.set(s, 0);
    return result;
  };
  return base::make<Side>({.matches = 0,
                           .wins = 0,
                           .structure = zero(),
                           .drone = zero(),
                           .operative = zero(),
                           .droneSeconds = 0,
                           .droneSecondsAtStructure = 0,
                           .operativeSecondsAtStructure = 0,
                           .operativeSecondsCovered = 0,
                           .lastHits = 0,
                           .earned = 0,
                           .deaths = 0,
                           .kills = 0,
                           .casts = 0,
                           .structuresTaken = 0});
}

double anatomyMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const auto a = args->options.get("a").orElse("");
  const auto b = args->options.get("b").orElse("");
  if (a.empty() || b.empty()) throw base::Error("anatomy needs --a and --b (bot types as in scripts.ts --help)");
  const auto mapId = args->options.get("map").orElse("backstreet");
  const auto modeId = args->options.get("mode").orElse(mapId == "district" ? "4v4" : "1v1");
  const auto seeds = seedList(args->options.get("seeds").orElse("1-5"));
  const BuildBook book{};
  if (!args->options.get("in").orElse("").empty()) {
    const auto raw = base::Json::parse(base::readTextFile(args->options["in"]));
    const auto teams =
        raw.isArray() ? raw.asArray()
        : raw["strong"].isArray()
            ? raw["strong"].asArray()
            : raw.asObject().keys().map([&](std::string name) { return base::Json(base::JsonObject{{"name", name}, {"build", raw[name]}}); });
    for (const auto& t : teams) {
      if (t["build"].truthy()) book.set(t["name"].asString(), base::castJson<base::Ref<bots::BuildSpec>>(t["build"]));
    }
  }
  const auto content = loadContent(mapId, modeId);
  const base::Record<base::Ref<Side>> sides{{a, side()}, {b, side()}};
  double minutes = 0;
  double matches = 0;
  for (const auto& seed : seeds) {
    for (const auto& swapped : base::Array<bool>{false, true}) {
      const auto first = swapped ? b : a;
      const auto second = swapped ? a : b;
      const auto runScriptMatchResult = runScriptMatch(content, base::make<MatchOptions>({.seed = seed,
                                                                                          .roster = teamOf(content, first, book),
                                                                                          .rosterB = teamOf(content, second, book),
                                                                                          .maxMinutes = 60,
                                                                                          .telemetry = true,
                                                                                          .keepLog = false}));
      const auto summary = runScriptMatchResult->summary;
      matches++;
      minutes += summary->durationSeconds / 60;
      for (const auto& team : base::Array<double>{0, 1}) {
        const auto s = sides[team == 0 ? first : second];
        const auto t = summary->teamTelemetry.orElse({})[team];
        s->matches++;
        if (summary->winner == (team == 0 ? "A" : "B")) s->wins++;
        for (const auto& src : DAMAGE_SOURCES()) {
          s->structure.set(src, s->structure[src] + t->structureDamage[src]);
          s->drone.set(src, s->drone[src] + t->droneDamage[src]);
          s->operative.set(src, s->operative[src] + t->operativeDamage[src]);
        }
        s->droneSeconds += t->droneSeconds;
        s->droneSecondsAtStructure += t->droneSecondsAtStructure;
        s->operativeSecondsAtStructure += t->operativeSecondsAtStructure;
        s->operativeSecondsCovered += t->operativeSecondsCovered;
        for (const auto& p : summary->players) {
          if (p->team != (team == 0 ? "A" : "B")) continue;
          s->lastHits += p->lastHits;
          s->earned += p->creditsEarned;
          s->deaths += p->deaths;
          s->kills += p->kills;
          s->casts += p->casts;
        }
        s->structuresTaken +=
            summary->structures
                .filter([&](base::Ref<StructureEvent> e) { return e->change != "restored" && base::startsWith(e->structure, team == 0 ? "B" : "A"); })
                .length();
      }
    }
  }
  const base::Array<std::string> lines{};
  lines.push(base::cat(mapId, " ", modeId, ": ", a, " against ", b, ", ", matches, " matches (seeds ", args->options.get("seeds").orElse("1-5"),
                       ", sides swapped), ", base::toFixed(minutes / matches, 1), " minutes on average. Per match and team:"));
  const auto row = [&](std::string label, base::Fn<std::string(base::Ref<Side>)> f) {
    lines.push(base::cat("  ", base::padEnd(label, 58), " ", base::padStart(f(sides[a]), 16), " ", base::padStart(f(sides[b]), 16)));
  };
  lines.push(base::cat("  ", base::padEnd("", 58), " ", base::padStart(base::slice(a, 0, 16), 16), " ", base::padStart(base::slice(b, 0, 16), 16)));
  const auto per = [&](double v, base::Ref<Side> s) {
    return base::toFixed(v / s->matches, 0);
  };
  row("wins", [&](base::Ref<Side> s) { return base::cat(s->wins, " of ", s->matches); });
  row("damage to structures: basic attacks of Operatives", [&](base::Ref<Side> s) { return per(s->structure["attack"], s); });
  row("damage to structures: Programs", [&](base::Ref<Side> s) { return per(s->structure["program"], s); });
  row("damage to structures: Drones", [&](base::Ref<Side> s) { return per(s->structure["drone"], s); });
  row("structures taken (Nodes, Gates, the Core)", [&](base::Ref<Side> s) { return base::toFixed(s->structuresTaken / s->matches, 1); });
  row("damage to enemy Drones: basic attacks of Operatives", [&](base::Ref<Side> s) { return per(s->drone["attack"], s); });
  row("damage to enemy Drones: Programs", [&](base::Ref<Side> s) { return per(s->drone["program"], s); });
  row("damage to enemy Drones: own Drones", [&](base::Ref<Side> s) { return per(s->drone["drone"], s); });
  row("damage to enemy Drones: own structures", [&](base::Ref<Side> s) { return per(s->drone["structure"], s); });
  row("damage to enemy Operatives: basic attacks", [&](base::Ref<Side> s) { return per(s->operative["attack"], s); });
  row("damage to enemy Operatives: Programs", [&](base::Ref<Side> s) { return per(s->operative["program"], s); });
  row("damage to enemy Operatives: Drones", [&](base::Ref<Side> s) { return per(s->operative["drone"], s); });
  row("damage to enemy Operatives: structures", [&](base::Ref<Side> s) { return per(s->operative["structure"], s); });
  row("Drone seconds lived", [&](base::Ref<Side> s) { return per(s->droneSeconds, s); });
  row("Drone seconds in range of an enemy structure", [&](base::Ref<Side> s) { return per(s->droneSecondsAtStructure, s); });
  row("Operative seconds in range of an enemy structure", [&](base::Ref<Side> s) { return per(s->operativeSecondsAtStructure, s); });
  row("  of those with two or more own Drones there", [&](base::Ref<Side> s) { return per(s->operativeSecondsCovered, s); });
  row("last hits", [&](base::Ref<Side> s) { return per(s->lastHits, s); });
  row("Credits earned", [&](base::Ref<Side> s) { return per(s->earned, s); });
  row("kills", [&](base::Ref<Side> s) { return base::toFixed(s->kills / s->matches, 1); });
  row("deaths", [&](base::Ref<Side> s) { return base::toFixed(s->deaths / s->matches, 1); });
  row("casts", [&](base::Ref<Side> s) { return per(s->casts, s); });
  base::consoleLog(lines.join("\n"));
  if (!args->options.get("out").orElse("").empty()) {
    base::writeTextFile(args->options["out"], base::Json(base::JsonObject{{"map", mapId},
                                                                          {"mode", modeId},
                                                                          {"a", a},
                                                                          {"b", b},
                                                                          {"matches", matches},
                                                                          {"minutes", minutes / matches},
                                                                          {"sides", base::toJson(sides)}})
                                                      .stringify(1) +
                                                  "\n");
  }
  return 0;
}

}  // namespace cl::league
