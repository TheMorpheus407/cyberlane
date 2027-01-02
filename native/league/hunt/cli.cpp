// Standing adversarial exploit hunt CLI: `cl-league hunt --minutes 125 --workers 24 --out <report>.md`
//
// Written for the port from packages/league/src/hunt/cli.ts (port/design/port-league.md): the same
// statements, with the program's arguments handed in (`cl-league hunt ...`) and the commit read from `.git` instead
// of a child process running git.
#include "league/hunt/cli.h"

#include "league/content.h"
#include "league/host.h"
#include "league/hunt/combatSearch.h"
#include "league/hunt/report.h"
#include "league/hunt/runtimeProbes.h"
#include "league/search/pool.h"
#include "sim/pricing/preview.h"
#include "sim/programs/registry.h"

namespace cl::league {

static std::string arg(base::Array<std::string> argv, std::string name, std::string fallback);
static double numArg(base::Array<std::string> argv, std::string name, double fallback);
static std::string gitShortCommit();
static base::Json candidateLine(base::Ref<HuntCandidateRecord> x, bool withInterval);

static std::string arg(base::Array<std::string> argv, std::string name, std::string fallback) {
  const double i = argv.indexOf(base::cat("--", name));
  return i >= 0 && argv.get(i + 1).has() ? argv[i + 1] : fallback;
}

static double numArg(base::Array<std::string> argv, std::string name, double fallback) {
  const std::string raw = arg(argv, name, "");
  if (raw.empty()) return fallback;
  const double v = base::toNumber(raw);
  return base::isFinite(v) ? v : fallback;
}

static std::string gitShortCommit() {
  return gitHeadShort();
}

/** One candidate as the snapshot's JSON names it: `confirm?.rate` and the like are left out where there is no confirmation. */
static base::Json candidateLine(base::Ref<HuntCandidateRecord> x, bool withInterval) {
  const base::JsonObject line{};
  line.set("id", x->id);
  line.set("origin", x->origin);
  line.set("openingPrice", x->openingPrice);
  line.set("summary", x->summary);
  line.set("rate", x->confirm != base::none ? base::Json((*x->confirm)->rate) : base::Json());
  line.set("games", x->confirm != base::none ? base::Json((*x->confirm)->games) : base::Json());
  if (withInterval) line.set("interval", x->confirm != base::none ? base::toJson((*x->confirm)->interval) : base::Json());
  line.set("spec", base::toJson(x->spec));
  return line;
}

double huntMain(base::Array<std::string> argv) {
  if (argv.includes("--help") || argv.includes("-h")) {
    base::consoleLog(
        "Usage: cl-league hunt [--hours N | --minutes N | --seconds N] [--workers N] [--seed N] [--pop N] [--gens N] [--ceiling 0.65] "
        "[--confirm-rounds 5] [--blocks a,b,c] "
        "[--out path.md]");
    return 0;
  }

  const double hours = numArg(argv, "hours", 0);
  const double minutes = numArg(argv, "minutes", hours > 0 ? hours * 60 : 5);
  const double seconds = numArg(argv, "seconds", minutes * 60);
  const double workers = base::max(1.0, base::floor(numArg(argv, "workers", base::max(1.0, availableParallelism() - 1))));
  const double seed = base::floor(numArg(argv, "seed", 20261121));
  const double population = base::max(6.0, base::floor(numArg(argv, "pop", 24)));
  const double maxGenerations = base::max(1.0, base::floor(numArg(argv, "gens", 10000)));
  const double winRateCeiling = numArg(argv, "ceiling", 0.65);
  const double confirmLowerBound = numArg(argv, "lower", 0.55);
  const double screenRounds = base::max(1.0, base::floor(numArg(argv, "screen-rounds", 1)));
  const double confirmRounds = base::max(1.0, base::floor(numArg(argv, "confirm-rounds", 5)));
  const double uptimeTrials = base::max(4.0, base::floor(numArg(argv, "uptime-trials", seconds >= 3600 ? 24 : 12)));
  const double refundSeqs = base::max(20.0, base::floor(numArg(argv, "refund-seqs", seconds >= 3600 ? 240 : 80)));
  // --blocks a,b,c: the hunt plays these blocks first (the rows of the ranked checklist that are not covered).
  const auto targetBlocks = base::split(arg(argv, "blocks", ""), ",").filter([](std::string b) { return base::length(b) > 0; });
  for (const auto& b : targetBlocks) {
    if (!sim::BLOCKS().has(b)) throw base::Error(base::cat("--blocks: unknown block \"", b, "\""));
  }
  const std::string outPath = arg(argv, "out", "");
  const std::string runId =
      arg(argv, "run-id", !outPath.empty() ? base::RegExp("\\.md$").replace(*base::split(outPath, "/").pop(), "") : base::cat("hunt-", seed));

  const std::string startedAt = isoDate(dateNow());
  const double startMs = dateNow();
  const double deadlineMs = startMs + seconds * 1000;
  std::string commit = arg(argv, "commit", "");
  if (commit.empty()) commit = getEnv("HUNT_COMMIT").orElse("");
  if (commit.empty()) commit = gitShortCommit();
  const double verifyRounds = base::max(0.0, base::floor(numArg(argv, "verify-rounds", confirmRounds >= 3 ? 12 : 0)));

  base::consoleLog(base::cat("[hunt:", runId, "] commit=", commit, " workers=", workers, " seed=", seed, " budget=", seconds, "s pop=", population,
                             " ceiling=", base::toFixed(winRateCeiling * 100, 0), "%"));

  // Phase 1: Runtime probes — Objectives (c) Uptime, (d) Refund/Lock, (e) Tick Cost.
  base::consoleLog(base::cat("[hunt:", runId, "] running objective (c): protected status uptime search (", uptimeTrials, " trials/bucket)..."));
  const auto uptime = huntUptime(seed, uptimeTrials);
  for (const auto& u : uptime) {
    base::consoleLog(base::cat("  uptime ", base::padEnd(base::str(u->bucket), 17), " max=", base::toFixed(u->maxObservedShare * 100, 1), "% / ",
                               base::toFixed(u->ceilingShare * 100, 0), "%  ", u->breached ? "BREACH" : "ok"));
  }

  base::consoleLog(base::cat("[hunt:", runId, "] running objective (d): buy/use/sell refund & lock fuzzer (", refundSeqs, " sequences)..."));
  const auto refund = huntRefundAndLock(seed, refundSeqs);
  base::consoleLog(base::cat("  refund ratio=", base::toFixed(refund->maxRefundToCostRatio, 4), " excess=", refund->maxCreditExcess,
                             " bypasses=", refund->lockBypasses, "  ", refund->breached ? "BREACH" : "ok"));

  base::consoleLog(base::cat("[hunt:", runId, "] running objective (e): 8-Operative tick-cost stress probe..."));
  const auto tickCost = huntTickCost(seed, 6, 15);
  base::consoleLog(base::cat("  tick max=", base::toFixed(tickCost->maxTickMs, 2), "ms mean=", base::toFixed(tickCost->meanTickMs, 2),
                             "ms peakEnt=", tickCost->peakEntities, "  ", tickCost->breached ? "BREACH" : "ok"));

  // Phase 2: Multi-threaded combat exploit search — Objectives (a) & (b).
  const auto content = loadContent("backstreet", "1v1");
  const auto preview = sim::createPreview(content->balance, content->pricing, content->mode->windowTicks);
  const auto pool = createPool(base::make<PoolOptions>({.workers = workers}));

  const auto writeSnapshot = [&](base::Ref<CombatHuntResult> combat) {
    const bool clean =
        !combat->breached && uptime.every([](base::Ref<UptimeProbeResult> u) { return !u->breached; }) && !refund->breached && !tickCost->breached;
    const auto report = base::make<HuntRunReport>({.runId = runId,
                                                   .commit = commit,
                                                   .startedAt = startedAt,
                                                   .finishedAt = isoDate(dateNow()),
                                                   .elapsedSeconds = (dateNow() - startMs) / 1000,
                                                   .workers = workers,
                                                   .seed = seed,
                                                   .winRateCeiling = winRateCeiling,
                                                   .confirmLowerBound = confirmLowerBound,
                                                   .combat = combat,
                                                   .uptime = uptime,
                                                   .refund = refund,
                                                   .tickCost = tickCost,
                                                   .clean = clean});
    if (!outPath.empty()) {
      makeDirectory(dirname(outPath));
      base::writeTextFile(outPath, formatHuntMarkdown(report));
      const std::string jsonPath = base::endsWith(outPath, ".md") ? base::RegExp("\\.md$").replace(outPath, ".json") : base::cat(outPath, ".json");
      const base::JsonObject lite = base::toJson(report).asObject();
      const base::JsonObject liteCombat = base::toJson(report->combat).asObject();
      liteCombat.set("bands", report->combat->bands.map([](base::Ref<BandSummary> b) {
        const base::JsonObject band = base::toJson(b).asObject();
        band.set("breaches", b->breaches.map([](base::Ref<HuntCandidateRecord> x) { return candidateLine(x, false); }));
        if (b->cheapestBreach != base::none) {
          const auto cheapest = *b->cheapestBreach;
          const base::JsonObject line{};
          line.set("id", cheapest->id);
          line.set("openingPrice", cheapest->openingPrice);
          line.set("rate", cheapest->confirm != base::none ? base::Json((*cheapest->confirm)->rate) : base::Json());
          band.set("cheapestBreach", line);
        } else {
          band.set("cheapestBreach", nullptr);
        }
        return base::Json(band);
      }));
      liteCombat.set("topOverall", report->combat->topOverall.map([](base::Ref<HuntCandidateRecord> x) { return candidateLine(x, true); }));
      liteCombat.set("breaches", report->combat->breaches.map([](base::Ref<HuntCandidateRecord> x) { return candidateLine(x, true); }));
      lite.set("combat", liteCombat);
      base::writeTextFile(jsonPath, base::Json(lite).stringify(2) + "\n");
    }
    return report;
  };

  double code = 0;
  try {
    const auto combat = runCombatHunt(
        pool, preview,
        base::make<CombatHuntOptions>(
            {.seed = seed,
             .deadlineMs = deadlineMs,
             .maxGenerations = maxGenerations,
             .population = population,
             .winRateCeiling = winRateCeiling,
             .confirmLowerBound = confirmLowerBound,
             .screenRounds = screenRounds,
             .confirmRounds = confirmRounds,
             .verifyRounds = verifyRounds,
             .map = "backstreet",
             .mode = "1v1",
             .maxMinutes = 35,
             .targetBlocks = targetBlocks,
             .blocks = sim::BLOCKS().keys().sort(),
             .onProgress = [&](base::Ref<CombatHuntResult> state) {
               const std::string elapsed = base::toFixed((dateNow() - startMs) / 60000, 1);
               const auto top = state->topOverall.get(0);
               base::consoleLog(base::cat(
                   "[hunt:", runId, "] gen=", state->generations, " elapsed=", elapsed, "m matches=", state->matchesPlayed,
                   " cands=", state->candidatesEvaluated, " breaches=", state->breaches.length(), " best=",
                   top.has() ? base::cat((*top)->id, "@", base::toFixed((*(*top)->confirm)->rate * 100, 1), "%(", (*top)->openingPrice, "Cr)")
                             : "none"));
               writeSnapshot(state);
             }}));
    const auto finalReport = writeSnapshot(combat);
    base::consoleLog(base::cat("[hunt:", runId, "] DONE in ", base::toFixed(finalReport->elapsedSeconds / 60, 1),
                               " min — verdict: ", finalReport->clean ? "CLEAN" : "BREACHES FOUND"));
    if (!outPath.empty()) base::consoleLog(base::cat("[hunt:", runId, "] report written to ", outPath));
    code = finalReport->clean ? 0 : 1;
  } catch (const base::Error&) {
    pool->close();
    throw;
  }
  pool->close();
  return code;
}

}  // namespace cl::league
