// node packages/league/src/cli/search.ts --out runs/search-1 [--seed 1] [--generations 6] [--population 40]
//      [--map backstreet --mode 1v1] [--jobs 8] [--rounds 2-5] [--elites 12] [--fresh 0.25] [--top 20]
//      [--budget 4500] [--set name=value,...] [--confirm-seeds 1-3] [--no-confirm]
// Searches the space of builds for configurations whose win rate does not fit their price, and writes into the
// output directory:
//   journal.jsonl   every match played; start the same command again to continue an interrupted run
//   entries.json    every build measured, with its matches
//   report.txt      ranking, price terms, blocks (also printed)
//   report.json     the same as data
//   top.json        the --top builds of each end as teams, for `evaluate.ts` and for `compare.ts --field`
//   confirm.txt     the --top strongest builds played by the generic script against the ten example scripts
//   confirm.json    the records of those matches (journal: confirm.journal.jsonl)
//
// The search plays with the fast TypeScript tactic against the registered builds: that finds candidates, and
// no more. What counts as a finding is what holds in the confirmation, where each candidate is played by the
// generic script package (content/scripts/bot-generic) against the reference group of the example scripts
// (`scripts.ts confirm`). The step runs after every search unless --no-confirm is given.
// At most twelve matches run at once. Exit code: 0 done, 1 error.
//
// Written for the port from packages/league/src/cli/search.ts (port/design/port-league.md): the
// confirmation, a child process of scripts.ts whose output was read, is the call `runScripts`.
#include "league/cli/search.h"

#include "league/args.h"
#include "league/cli/scripts.h"
#include "league/host.h"
#include "league/search/pool.h"
#include "league/search/report.h"
#include "league/search/search.h"
#include "league/search/setup.h"

namespace cl::league {

namespace {

struct ConfirmResult {
  double code;
  std::string text;
};
CL_FIELDS(ConfirmResult, code, text);

}  // namespace

static base::Ref<ConfirmResult> confirm(std::string out, std::string mapId, std::string modeId, double top, std::string seeds, double jobs);

/** The confirmation: `scripts.ts confirm` on the search's strongest builds. */
static base::Ref<ConfirmResult> confirm(std::string out, std::string mapId, std::string modeId, double top, std::string seeds, double jobs) {
  const auto args = base::Array<std::string>{"confirm",
                                             "--in",
                                             joinPath(out, "top.json"),
                                             "--top",
                                             base::str(top),
                                             "--map",
                                             mapId,
                                             "--mode",
                                             modeId,
                                             "--seeds",
                                             seeds,
                                             "--jobs",
                                             base::str(jobs),
                                             "--journal",
                                             joinPath(out, "confirm.journal.jsonl"),
                                             "--out",
                                             joinPath(out, "confirm.json")};
  try {
    const auto run = runScripts(args);
    return base::make<ConfirmResult>({.code = run->code, .text = run->text});
  } catch (const base::Error& err) {
    // What the child process wrote to its error stream before it ended with 1.
    writeStderr(err.message() + "\n");
    return base::make<ConfirmResult>({.code = 1, .text = ""});
  }
}

double searchMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const base::Opt<std::string> outOption = args->options.get("out");
  if (!outOption.has() || outOption->empty()) throw base::Error("--out <directory> is required: the journal there makes the run resumable");
  const std::string out = *outOption;
  makeDirectory(out);
  const std::string mapId = args->options.get("map").orElse("backstreet");
  const std::string modeId = args->options.get("mode").orElse(mapId == "district" ? "4v4" : "1v1");
  const auto d = evaluationDefaults(mapId, modeId);
  const auto coefficients = coefficientOverrides(args->options.get("set"));
  if (coefficients) d->evaluation->coefficients = coefficients;
  if (!args->options.get("rounds").orElse("").empty()) {
    const auto parts = base::split(args->options["rounds"], "-").map([](std::string s) { return base::toNumber(s); });
    const double lo = parts[0];
    const auto hi = parts.get(1);
    d->evaluation->minRounds = lo;
    d->evaluation->maxRounds = hi.has() ? *hi : lo;
  }
  const double budget = intOption(args, "budget", d->budget);
  const double top = intOption(args, "top", 20);
  const auto preview = previewFor(mapId, modeId, coefficients);
  const auto pool = createPool(base::make<PoolOptions>({.workers = intOption(args, "jobs", 8), .journal = joinPath(out, "journal.jsonl")}));
  const double started = base::nowMs();
  const auto options =
      base::make<SearchOptions>({.seed = intOption(args, "seed", 1),
                                 .generations = intOption(args, "generations", 6),
                                 .population = intOption(args, "population", 40),
                                 .elites = intOption(args, "elites", 12),
                                 .fresh = !args->options.get("fresh").orElse("").empty() ? base::toNumber(args->options["fresh"]) : 0.25,
                                 .evaluation = d->evaluation,
                                 .focus = base::enumFrom<Focus>(args->options.get("focus").orElse("none")),
                                 .budget = budget,
                                 .margin = 0.1});
  const auto save = [&](base::Array<base::Ref<Entry>> entries) {
    const base::JsonObject optionsJson = base::toJson(options).asObject();
    const base::JsonObject evaluation = base::toJson(options->evaluation).asObject();
    evaluation.set("refs", base::toJson(options->evaluation->refs.map([](base::Ref<TeamSpec> r) { return r->name; })));
    optionsJson.set("evaluation", evaluation);
    const base::JsonObject saved{};
    saved.set("options", optionsJson);
    saved.set("entries", base::toJson(entries));
    base::writeTextFile(joinPath(out, "entries.json"), base::Json(saved).stringify() + "\n");
  };
  const auto entries = runSearch(pool, preview, options, [&](base::Ref<SearchProgress> p, base::Array<base::Ref<Entry>> all) {
    const double elapsed = (base::nowMs() - started) / 1000;
    writeStderr(base::cat("generation ", p->generation, ": ", p->evaluated, " builds, ", pool->stats->played, " matches played and ",
                          pool->stats->fromJournal, " from the journal, ", base::toFixed(elapsed, 0), " s; best ",
                          p->best
                              .map([](base::Ref<SearchProgressBest> b) {
                                return base::cat(b->id, " ", base::toFixed(b->rate * 100, 0), " % (", b->excess >= 0 ? "+" : "",
                                                 base::toFixed(b->excess * 100, 0), ")");
                              })
                              .join(", "),
                          "\n"));
    save(all);
  });
  pool->close();
  const double elapsed = (base::nowMs() - started) / 1000;
  const auto report = analyseEntries(entries, preview, base::make<AnalyseOptions>({.budget = budget, .margin = 0.1, .z = d->evaluation->z}));
  const std::string text =
      formatReport(report, top) + base::cat("\n\n", pool->workers, " worker threads; ", pool->stats->played, " matches played in this run (",
                                            base::toFixed(pool->stats->cpuSeconds, 0), " s of simulation, ",
                                            base::toFixed(pool->stats->gameMinutes, 0), " game minutes), ", pool->stats->fromJournal,
                                            " taken from the journal; ", base::toFixed(elapsed, 0), " s elapsed.");
  base::consoleLog(text);
  base::writeTextFile(joinPath(out, "report.txt"), text + "\n");
  base::writeTextFile(joinPath(out, "report.json"), base::stringify(report) + "\n");
  const base::Map<std::string, base::Ref<Entry>> byId{};
  for (const auto& e : entries) byId.set(e->id, e);
  const auto strong = report->findings.slice(0, top).map([&](base::Ref<Finding> f) { return searchTeamOf(f->id, (*byId.get(f->id))->genome); });
  const auto weak = report->findings.slice(-top).reverse().map([&](base::Ref<Finding> f) { return searchTeamOf(f->id, (*byId.get(f->id))->genome); });
  const base::JsonObject topJson{};
  topJson.set("strong", base::toJson(strong));
  topJson.set("weak", base::toJson(weak));
  base::writeTextFile(joinPath(out, "top.json"), base::Json(topJson).stringify(1) + "\n");
  save(entries);
  if (!args->options.has("no-confirm")) {
    const std::string seeds = args->options.get("confirm-seeds").orElse(mapId == "district" ? "1" : "1-3");
    writeStderr(
        base::cat("confirmation: the ", top, " strongest builds, played by the generic script against the example scripts (seeds ", seeds, ")\n"));
    const auto result = confirm(out, mapId, modeId, top, seeds, base::min(12.0, intOption(args, "jobs", 8)));
    if (result->code == 1) throw base::Error("the confirmation failed");
    const std::string header =
        "Confirmation. The ranking above was played with the TypeScript tactic against the registered builds; this is the same builds played by the "
        "generic script against the "
        "example scripts. Only this table says what a build is worth.\n\n";
    base::consoleLog("\n" + header + result->text);
    base::writeTextFile(joinPath(out, "confirm.txt"), header + result->text);
  }
  return 0;
}

}  // namespace cl::league
