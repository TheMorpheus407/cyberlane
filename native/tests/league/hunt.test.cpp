// Fast unit verification of the standing adversarial exploit hunt modules across all 5 objectives.
#include "base/test.h"
#include "league/content.h"
#include "league/host.h"
#include "league/hunt/combatSearch.h"
#include "league/hunt/report.h"
#include "league/hunt/runtimeProbes.h"
#include "league/hunt/seeds.h"
#include "league/search/pool.h"
#include "sim/pricing/preview.h"

namespace cl::league {

CL_TEST("hunt seeds: all red-team archetypes validate and price cleanly") {
  const auto c = loadContent("backstreet", "1v1");
  const auto preview = sim::createPreview(c->balance, c->pricing, c->mode->windowTicks);
  const auto seeds = adversarialSeeds(preview);
  test::ok(seeds.length() >= 12, base::cat("expected >= 12 valid red-team seeds, got ", seeds.length()));
  for (const auto& s : seeds) {
    test::ok(s->openingPrice > 0, base::cat("seed ", s->id, " should have positive price"));
  }
}

CL_TEST("hunt objectives (c, d, e): uptime ceilings, refund/lock fuzz, and 8-Operative tick cost pass cleanly") {
  const auto uptime = huntUptime(42, 4);
  test::equal(uptime.length(), 6, "all 6 protected uptime buckets probed");
  for (const auto& u : uptime) {
    test::equal(u->breached, false, base::cat("uptime breach on ", base::str(u->bucket), ": ", u->breachDetail.orElse("undefined")));
  }

  const auto refund = huntRefundAndLock(42, 20);
  test::equal(refund->breached, false, base::cat("refund/lock breach: ", refund->breachDetails.join("; ")));
  test::equal(refund->lockBypasses, 0);
  test::equal(refund->maxCreditExcess, 0);
  test::ok(refund->maxRefundToCostRatio <= 1.00001);

  const auto tickCost = huntTickCost(42, 3, test::timeLimit(25));
  test::equal(tickCost->breached, false, base::cat("tick cost breach: max=", base::toFixed(tickCost->maxTickMs, 2), "ms"));
  test::ok(tickCost->peakEntities < 400);
}

CL_TEST("hunt objectives (a, b) & markdown formatter: runs combat hunt smoke generation cleanly") {
  const auto c = loadContent("backstreet", "1v1");
  const auto preview = sim::createPreview(c->balance, c->pricing, c->mode->windowTicks);
  const auto pool = createPool(base::make<PoolOptions>({.workers = 2}));
  try {
    const auto combat = runCombatHunt(pool, preview,
                                      base::make<CombatHuntOptions>({
                                          .seed = 99,
                                          .deadlineMs = dateNow() + 30'000,
                                          .maxGenerations = 1,
                                          .population = 2,
                                          .winRateCeiling = 0.65,
                                          .confirmLowerBound = 0.55,
                                          .screenRounds = 1,
                                          .confirmRounds = 0,
                                          .map = "backstreet",
                                          .mode = "1v1",
                                          .maxMinutes = 20,
                                          .refNames = base::Array<std::string>{"poke", "tank"},
                                      }));
    test::equal(combat->generations, 1);
    test::equal(combat->bands.length(), 4);
    test::ok(combat->matchesPlayed >= 8);
    const auto md = formatHuntMarkdown(base::make<HuntRunReport>({
        .runId = "smoke",
        .commit = "test",
        .startedAt = isoDate(dateNow()),
        .finishedAt = isoDate(dateNow()),
        .elapsedSeconds = 1,
        .workers = 2,
        .seed = 99,
        .winRateCeiling = 0.65,
        .confirmLowerBound = 0.55,
        .combat = combat,
        .uptime = {},
        .refund = base::make<RefundProbeResult>({
            .sequences = 1,
            .maxRefundToCostRatio = 1,
            .maxCreditExcess = 0,
            .lockBypasses = 0,
            .breached = false,
            .breachDetails = {},
        }),
        .tickCost = base::make<TickCostProbeResult>({
            .buildsTested = 1,
            .maxTickMs = 1,
            .meanTickMs = 0.5,
            .peakEntities = 20,
            .worstBuildDesc = "x",
            .worstBuildPrice = 500,
            .worstMsPerCredit = 0.001,
            .ceilingTickMs = 15,
            .breached = false,
        }),
        .clean = true,
    }));
    test::ok(base::includes(md, "Exploit Hunt Report"));
  } catch (...) {
    pool->close();
    throw;
  }
  pool->close();
}

}  // namespace cl::league
