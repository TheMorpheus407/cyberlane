// node packages/league/src/cli/rates.ts --map backstreet --mode 1v1 --seeds 1-4 [--builds poke,burst]
//      [--field file.json] [--jobs 8] [--journal file.jsonl] [--out file.json]
// Plays the builds against each other with telemetry and prints what players reach per minute: attacks landed
// by class of target, Program hits, last hits, metres walked, Integrity lost. These are the numbers behind the
// availability coefficients of content/pricing.json.
#include "league/cli/rates.h"

#include "base/host.h"
#include "bots/builds.h"
#include "league/args.h"
#include "league/rates.h"
#include "league/search/jobs.h"
#include "league/search/pool.h"
#include "league/search/setup.h"

namespace cl::league {

double ratesMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const std::string mapId = args->options.get("map").orElse("backstreet");
  const std::string modeId = args->options.get("mode").orElse(mapId == "district" ? "4v4" : "1v1");
  const auto names = args->options.has("builds") ? base::split(args->options["builds"], ",") : bots::BUILD_NAMES();
  const auto teams =
      names.filter([&](std::string n) { return base::length(n) > 0; }).map([&](std::string name) { return base::make<TeamSpec>({.name = name}); });
  if (!args->options.get("field").orElse("").empty()) {
    for (const auto& t : base::castJson<base::Array<base::Ref<TeamSpec>>>(base::Json::parse(base::readTextFile(args->options["field"]))))
      teams.push(t);
  }
  const auto pool = createPool(base::make<PoolOptions>({.workers = intOption(args, "jobs", 8), .journal = args->options.get("journal")}));
  const auto result = measureRates(pool, base::make<RatesOptions>({
                                             .map = mapId,
                                             .mode = modeId,
                                             .seeds = seedList(args->options.get("seeds").orElse("1-4")),
                                             .teams = teams,
                                             .maxMinutes = mapId == "district" ? 60.0 : 40.0,
                                             .coefficients = coefficientOverrides(args->options.get("set")),
                                         }));
  pool->close();
  base::consoleLog(formatRates(result));
  base::consoleLog(base::cat(pool->workers, " worker threads, ", pool->stats->played, " matches played (", base::toFixed(pool->stats->cpuSeconds, 0),
                             " s of simulation), ", pool->stats->fromJournal, " from the journal"));
  if (!args->options.get("out").orElse("").empty()) base::writeTextFile(args->options["out"], base::stringify(result, 2) + "\n");
  return 0;
}

}  // namespace cl::league
