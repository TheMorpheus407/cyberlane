// node packages/league/src/cli/compare.ts --map backstreet --mode 1v1 --seeds 1-10 [--builds poke,burst]
//      [--samples 3,6,9,12] [--jobs 8] [--journal file.jsonl] [--out file.json] [--markdown]
//      [--set stunPerSecond=140,droneValue=0.1] [--field file.json]
// Plays every build against every other over the seeds, with the sides swapped, and prints the table of win
// rates and build prices. Matches run on up to eight worker threads; with --journal the run can be interrupted
// and continued. --set replaces coefficients of content/pricing.json for this run. --field adds the builds of a
// file written by the search (a list of { name, build }). Exit code: 0 every match ended, 2 some match hit the
// safety limit, 1 error.
#include "league/cli/compare.h"

#include "bots/builds.h"
#include "league/args.h"
#include "league/compare-pool.h"
#include "league/compare.h"
#include "league/host.h"
#include "league/search/jobs.h"
#include "league/search/pool.h"
#include "league/search/search.h"
#include "league/search/setup.h"

namespace cl::league {

double compareMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const std::string mapId = args->options.get("map").orElse("backstreet");
  const std::string modeId = args->options.get("mode").orElse(mapId == "district" ? "4v4" : "1v1");
  const auto seeds = seedList(args->options.get("seeds").orElse("1-10"));
  const auto names = !args->options.get("builds").orElse("").empty() ? base::split(args->options["builds"], ",") : bots::BUILD_NAMES();
  const auto samples = !args->options.get("samples").orElse("").empty()
                           ? base::split(args->options["samples"], ",").map([](std::string s) { return base::toNumber(s); })
                       : mapId == "district" ? base::Array<double>{5, 10, 15, 20}
                                             : base::Array<double>{3, 6, 9, 12};
  // --dodging: every build steps out of what it can (the search's reference group), as prices assume.
  const auto picked = names.filter([](std::string n) { return base::length(n) > 0; });
  const auto teams =
      args->options.has("dodging") ? referenceGroup(picked) : picked.map([](std::string name) { return base::make<TeamSpec>({.name = name}); });
  if (!args->options.get("field").orElse("").empty()) {
    for (const auto& t : base::castJson<base::Array<base::Ref<TeamSpec>>>(base::Json::parse(base::readTextFile(args->options["field"]))))
      teams.push(t);
  }
  const auto pool = createPool(base::make<PoolOptions>({.workers = intOption(args, "jobs", 8), .journal = args->options.get("journal")}));
  const base::Cell<double> last(0);
  const auto result = compareWithPool(pool, base::make<PoolCompareOptions>({
                                                .map = mapId,
                                                .mode = modeId,
                                                .seeds = seeds,
                                                .teams = teams,
                                                .sampleMinutes = samples,
                                                .coefficients = coefficientOverrides(args->options.get("set")),
                                                .onProgress = base::Fn<void(double, double)>([=](double done, double total) {
                                                  // A line of progress every tenth of the way, on stderr so that the table on stdout stays clean.
                                                  const double tenth = base::floor((done * 10) / total);
                                                  if (tenth > last.get()) {
                                                    last.set(tenth);
                                                    writeStderr(base::cat("  ", done, " of ", total, " matches\n"));
                                                  }
                                                }),
                                            }));
  pool->close();
  base::consoleLog(formatComparison(result));
  base::consoleLog(base::cat(pool->workers, " worker threads, ", pool->stats->played, " matches played (", base::toFixed(pool->stats->cpuSeconds, 0),
                             " s of simulation), ", pool->stats->fromJournal, " from the journal"));
  base::consoleLog("");
  if (args->options.has("markdown")) base::consoleLog(markdownComparison(result) + "\n");
  const auto out = outliers(result);
  if (out.length() == 0) base::consoleLog("no build is more than 15 points away from a win rate of one half");
  for (const auto& o : out) base::consoleLog(base::cat("outlier: ", o->name, " at ", base::toFixed(o->winRate * 100, 0), " %: ", o->verdict));
  if (!args->options.get("out").orElse("").empty()) base::writeTextFile(args->options["out"], base::stringify(result, 2) + "\n");
  return result->unfinished == 0 ? 0 : 2;
}

}  // namespace cl::league
