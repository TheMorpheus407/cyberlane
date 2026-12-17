// node packages/league/src/cli/calibrate.ts --coef structureValue --values 1,2,3,4 --family control
//      [--map backstreet --mode 1v1] [--rounds 3] [--set other=value,...] [--jobs 8] [--journal file.jsonl]
// Sets one coefficient of the price function from data: for each value, a family of builds whose price hangs
// on that coefficient plays the reference group (every build priced with the same value), and the table shows
// the family's win rate. The value at which the family wins half of its matches is the one at which its price
// fits its strength. Families: `control` (Augments only), or registered builds by name (`burst,zone`), or
// `file:<top.json of a search>` (its strong builds).
#include "league/cli/calibrate.h"

#include "bots/builds.h"
#include "league/args.h"
#include "league/search/evaluate.h"
#include "league/search/genome.h"
#include "league/search/jobs.h"
#include "league/search/pool.h"
#include "league/search/search.h"
#include "league/search/setup.h"
#include "league/search/stats.h"

namespace cl::league {

static base::Array<base::Ref<TeamSpec>> family(std::string spec);

static base::Array<base::Ref<TeamSpec>> family(std::string spec) {
  if (spec == "control")
    return CONTROL_PLANS().map(
        [](base::Array<std::string> plan, double i) { return searchTeamOf(base::cat("control-", i + 1), augmentGenome(plan)); });
  if (base::startsWith(spec, "file:")) {
    return base::castJson<base::Array<base::Ref<TeamSpec>>>(base::Json::parse(base::readTextFile(base::slice(spec, 5)))["strong"]);
  }
  return base::split(spec, ",").map([](std::string name) {
    if (!bots::BUILDS().has(name)) throw base::Error(base::cat("unknown build \"", name, "\""));
    return searchTeamOf(name, fromBuildSpec(bots::BUILDS()[name]));
  });
}

double calibrateMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const auto coef = args->options.get("coef");
  if (!coef.has() || coef->empty() || args->options.get("values").orElse("").empty()) {
    throw base::Error("--coef <name> and --values a,b,c are required");
  }
  const auto values = base::split(args->options["values"], ",").map([](std::string s) { return base::toNumber(s); });
  const std::string mapId = args->options.get("map").orElse("backstreet");
  const std::string modeId = args->options.get("mode").orElse(mapId == "district" ? "4v4" : "1v1");
  const auto teams = family(args->options.get("family").orElse("control"));
  const auto fixed = coefficientOverrides(args->options.get("set")).orElse(base::Record<double>{});
  const double rounds = intOption(args, "rounds", 3);
  const auto pool = createPool(base::make<PoolOptions>({.workers = intOption(args, "jobs", 8), .journal = args->options.get("journal")}));
  base::consoleLog(
      base::cat(*coef, " on ", mapId, " ", modeId, ": ", teams.length(), " builds against the reference group, ", rounds, " rounds each"));
  base::consoleLog(base::Array<std::string>{base::padEnd(*coef, 18)}
                       .concat(teams.map([](base::Ref<TeamSpec> t) { return base::padStart(base::slice(t->name, 0, 10), 11); }))
                       .concat(base::Array<std::string>{base::padStart("family", 9), base::padStart("interval", 14)})
                       .join(" "));
  for (const auto& value : values) {
    const auto d = evaluationDefaults(mapId, modeId);
    // No early stopping: every value gets the same matches, so the rows can be compared.
    const auto o = base::make<EvalOptions>(*d->evaluation);
    o->minRounds = rounds;
    o->maxRounds = rounds;
    o->coefficients = fixed.clone();
    o->coefficients->set(*coef, value);
    const auto evals = evaluateMany(pool, teams, o);
    double wins = 0;
    double games = 0;
    for (const auto& e : evals) {
      wins += e->wins;
      games += e->games;
    }
    const auto ci = wilson(wins, games);
    base::consoleLog(
        base::Array<std::string>{base::padEnd(base::str(value), 18)}
            .concat(evals.map([](base::Ref<SearchEvaluation> e) { return base::padStart(base::cat(base::toFixed(e->rate * 100, 0), " %"), 11); }))
            .concat(base::Array<std::string>{
                base::padStart(base::cat(base::toFixed((wins / games) * 100, 0), " %"), 9),
                base::padStart(base::cat(base::toFixed(ci->low * 100, 0), " to ", base::toFixed(ci->high * 100, 0), " %"), 14)})
            .join(" "));
  }
  pool->close();
  base::consoleLog(base::cat(pool->stats->played, " matches played (", base::toFixed(pool->stats->cpuSeconds, 0), " s of simulation), ",
                             pool->stats->fromJournal, " from the journal"));
  return 0;
}

}  // namespace cl::league
