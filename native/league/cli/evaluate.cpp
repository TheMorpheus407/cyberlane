// node packages/league/src/cli/evaluate.ts --in runs/search-1/top.json [--which strong|weak] [--map district]
//      [--rounds 2] [--jobs 8] [--journal file.jsonl] [--set name=value,...] [--markdown] [--out file.json]
// Measures the builds of a search's top.json again against the reference group: on another map, with more
// rounds, or (run from a later commit) under a changed price function. Prints one row per build: win rate with
// its interval, the price in play, and the price at the budget. Exit code: 0 done, 1 error.
#include "league/cli/evaluate.h"

#include "bots/builds.h"
#include "league/args.h"
#include "league/search/evaluate.h"
#include "league/search/genome.h"
#include "league/search/jobs.h"
#include "league/search/pool.h"
#include "league/search/setup.h"
#include "league/search/stats.h"

namespace cl::league {

double evaluateMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  if (args->options.get("in").orElse("").empty()) throw base::Error("--in <top.json> is required");
  const auto file = base::Json::parse(base::readTextFile(args->options["in"]));
  const auto teams =
      base::castJson<base::Array<base::Ref<TeamSpec>>>(args->options.get("which").orElse("") == "weak" ? file["weak"] : file["strong"]);
  const auto mapId = args->options.get("map").orElse("backstreet");
  const auto modeId = args->options.get("mode").orElse(mapId == "district" ? "4v4" : "1v1");
  const auto d = evaluationDefaults(mapId, modeId);
  const auto coefficients = coefficientOverrides(args->options.get("set"));
  const double rounds = intOption(args, "rounds", mapId == "district" ? 1 : 3);
  const auto o = base::make<EvalOptions>(*d->evaluation);
  o->minRounds = rounds;
  o->maxRounds = rounds;
  o->coefficients = coefficients;
  const auto preview = previewFor(mapId, modeId, coefficients);
  const auto pool = createPool(base::make<PoolOptions>({.workers = intOption(args, "jobs", 8), .journal = args->options.get("journal")}));
  const double started = base::nowMs();
  const auto evals = evaluateMany(pool, teams, o);
  pool->close();
  const double elapsed = (base::nowMs() - started) / (1e9 / 1e6);
  const bool md = args->options.has("markdown");
  base::consoleLog(base::cat(mapId, " ", modeId, ": ", teams.length(), " builds against the reference group, ", rounds, " round(s), ",
                             evals.length() > 0 ? evals[0]->games : 0, " matches each; ", pool->stats->played, " matches played in ",
                             base::toFixed(elapsed, 0), " s (", base::toFixed(pool->stats->cpuSeconds, 0), " s of simulation), ",
                             pool->stats->fromJournal, " from the journal"));
  base::consoleLog(md ? "| build | wins | rate | 90 % interval | P(E) in play | P(E) at the budget |\n|---|---|---|---|---|---|"
                      : base::Array<std::string>{base::padEnd("build", 10), base::padStart("wins", 9), base::padStart("rate", 6),
                                                 base::padStart("interval", 13), base::padEnd("  P(E) in play", 30), "at budget"}
                            .join(" "));
  double over = 0;
  evals.forEach([&](base::Ref<SearchEvaluation> e, double i) {
    const auto ci = wilson(e->wins, e->games, 1.64);
    const auto at = buildAt(fromBuildSpec(*teams[i]->build), d->budget, preview);
    if (e->rate > 0.65) over++;
    const auto cells = base::Array<std::string>{e->name,
                                                base::cat(e->wins, "/", e->games),
                                                base::cat(base::toFixed(e->rate * 100, 0), " %"),
                                                base::cat(base::toFixed(ci->low * 100, 0), " to ", base::toFixed(ci->high * 100, 0), " %"),
                                                e->priceAt.map([](double p) { return base::toFixed(p, 0); }).join(" / "),
                                                base::str(at->price)};
    base::consoleLog(md ? base::cat("| ", cells.join(" | "), " |")
                        : base::Array<std::string>{base::padEnd(cells[0], 10), base::padStart(cells[1], 9), base::padStart(cells[2], 6),
                                                   base::padStart(cells[3], 13), base::padEnd("  " + cells[4], 30), cells[5]}
                              .join(" "));
  });
  const double mean = evals.reduce([](double s, base::Ref<SearchEvaluation> e) { return s + e->rate; }, 0.0) / base::max(1, evals.length());
  base::consoleLog(base::cat("mean win rate ", base::toFixed(mean * 100, 0), " %; ", over, " of ", evals.length(), " builds above 65 %"));
  if (args->options.has("verbose"))
    teams.forEach([](base::Ref<TeamSpec> t) { base::consoleLog(base::cat(t->name, "\n", describeGenome(fromBuildSpec(*t->build)))); });
  if (!args->options.get("out").orElse("").empty()) {
    base::writeTextFile(args->options["out"], base::stringify(evals.map([](base::Ref<SearchEvaluation> e) {
                                                return base::JsonObject{{"name", e->name},
                                                                        {"games", e->games},
                                                                        {"wins", e->wins},
                                                                        {"rate", e->rate},
                                                                        {"priceAt", base::toJson(e->priceAt)},
                                                                        {"refPriceAt", base::toJson(e->refPriceAt)},
                                                                        {"minutes", e->minutes}};
                                              }),
                                                              1) +
                                                  "\n");
  }
  return 0;
}

}  // namespace cl::league
