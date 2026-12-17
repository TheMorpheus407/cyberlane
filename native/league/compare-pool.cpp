// The build comparison of compare.ts, played in parallel on the league's pool: same pairings, same result shape,
// plus a 95 % interval for every win rate.
#include "league/compare-pool.h"

#include <tuple>

#include "base/host.h"
#include "league/search/stats.h"

namespace cl::league {

namespace {

struct CompareWithPoolMeta {
  double i;
  double j;
  bool swapped;
};
CL_FIELDS(CompareWithPoolMeta, i, j, swapped);

struct CompareWithPoolTally {
  double matches;
  double wins;
  double half;
  base::Array<double> priceSum;
  base::Array<double> priceN;
  double kills;
  double deaths;
  double casts;
  double minutes;
};
CL_FIELDS(CompareWithPoolTally, matches, wins, half, priceSum, priceN, kills, deaths, casts, minutes);

}  // namespace

/**
 * Every team against every other over the seeds with swapped sides. Draws and unfinished matches count as half
 * a win for each side in the interval; the `wins` column counts wins only.
 */
base::Ref<CompareResult> compareWithPool(base::Ref<Pool> pool, base::Ref<PoolCompareOptions> o) {
  const auto names = o->teams.map([&](base::Ref<TeamSpec> t) { return t->name; });
  const base::Array<base::Ref<MatchJob>> jobs{};
  const base::Array<base::Ref<CompareWithPoolMeta>> meta{};
  for (double i = 0; i < names.length(); i++) {
    for (double j = i + 1; j < names.length(); j++) {
      for (const auto& seed : o->seeds) {
        for (const auto& swapped : base::Array<bool>{false, true}) {
          const auto a = swapped ? o->teams[j] : o->teams[i];
          const auto b = swapped ? o->teams[i] : o->teams[j];
          const auto job = base::make<MatchJob>({.map = o->map,
                                                 .mode = o->mode,
                                                 .seed = seed,
                                                 .a = a,
                                                 .b = b,
                                                 .sampleMinutes = o->sampleMinutes,
                                                 .maxMinutes = o->maxMinutes.orElse(60)});
          if (o->coefficients) job->coefficients = o->coefficients;
          jobs.push(job);
          meta.push(base::make<CompareWithPoolMeta>({.i = i, .j = j, .swapped = swapped}));
        }
      }
    }
  }
  const double started = base::nowMs();
  const auto outcomes = pool->run(jobs, o->onProgress);
  const double elapsed = (base::nowMs() - started) / (1e9 / 1e6);
  const auto tally = names.map([&](std::string) {
    return base::make<CompareWithPoolTally>({.matches = 0,
                                             .wins = 0,
                                             .half = 0,
                                             .priceSum = o->sampleMinutes.map([&](double) { return 0.0; }),
                                             .priceN = o->sampleMinutes.map([&](double) { return 0.0; }),
                                             .kills = 0,
                                             .deaths = 0,
                                             .casts = 0,
                                             .minutes = 0});
  });
  const base::Map<std::string, base::Ref<PairResult>> pairs{};
  double unfinished = 0;
  double gameMinutes = 0;
  double shortest = base::Infinity;
  double longest = 0;
  for (double k = 0; k < jobs.length(); k++) {
    const auto metaEntry = meta[k];
    const double i = metaEntry->i;
    const double j = metaEntry->j;
    const bool swapped = metaEntry->swapped;
    const auto r = outcomes[k];
    const auto key = base::cat(i, ":", j);
    auto pair = pairs.get(key);
    if (!pair) {
      pair = base::make<PairResult>({.a = names[i], .b = names[j], .winsA = 0, .winsB = 0, .other = 0});
      pairs.set(key, *pair);
    }
    gameMinutes += r->minutes;
    shortest = base::min(shortest, r->minutes);
    longest = base::max(longest, r->minutes);
    if (r->winner == MatchOutcomeWinner::none) unfinished++;
    const double winner = r->winner == MatchOutcomeWinner::A ? (swapped ? j : i) : r->winner == MatchOutcomeWinner::B ? (swapped ? i : j) : -1;
    if (winner == i)
      (*pair)->winsA++;
    else if (winner == j)
      (*pair)->winsB++;
    else
      (*pair)->other++;
    const base::Array<std::tuple<double, base::Ref<TeamOutcome>>> sides{
        {swapped ? j : i, r->a},
        {swapped ? i : j, r->b},
    };
    for (const auto& [idx, side] : sides) {
      const auto t = tally[idx];
      t->matches++;
      t->minutes += r->minutes;
      if (winner == idx)
        t->wins++;
      else if (winner == -1)
        t->half++;
      t->kills += side->kills;
      t->deaths += side->deaths;
      t->casts += side->casts;
      for (double s = 0; s < side->price.length(); s++) {
        if (side->price[s] < 0) continue;
        t->priceSum.set(s, t->priceSum[s] + side->price[s]);
        t->priceN.set(s, t->priceN[s] + 1);
      }
    }
  }
  const auto builds = names.map([&](std::string name, double idx) {
    const auto t = tally[idx];
    const auto ci = wilson(t->wins + t->half / 2, t->matches);
    return base::make<BuildResult>({
        .name = name,
        .matches = t->matches,
        .wins = t->wins,
        .winRate = t->matches > 0 ? t->wins / t->matches : 0,
        .low = ci->low,
        .high = ci->high,
        .priceAt = t->priceSum.map([&](double s, double k) { return t->priceN[k] > 0 ? s / t->priceN[k] : 0; }),
        .kills = t->matches > 0 ? t->kills / t->matches : 0,
        .deaths = t->matches > 0 ? t->deaths / t->matches : 0,
        .casts = t->matches > 0 ? t->casts / t->matches : 0,
        .minutes = t->matches > 0 ? t->minutes / t->matches : 0,
    });
  });
  return base::make<CompareResult>({.mode = o->mode,
                                    .map = o->map,
                                    .seeds = o->seeds,
                                    .sampleMinutes = o->sampleMinutes,
                                    .builds = builds,
                                    .pairs = pairs.values().toArray(),
                                    .matches = jobs.length(),
                                    .unfinished = unfinished,
                                    .gameMinutes = gameMinutes,
                                    .wallSeconds = elapsed,
                                    .shortest = jobs.length() > 0 ? shortest : 0,
                                    .longest = longest});
}

/** The table of a comparison as Markdown rows, for the design documents. */
std::string markdownComparison(base::Ref<CompareResult> r) {
  const base::Array<std::string> lines{};
  lines.push(base::cat("| build | wins | rate | 95 % interval | ",
                       r->sampleMinutes.map([&](double m) { return base::cat("P at ", m, " min"); }).join(" | "), " | kills | deaths | casts |"));
  lines.push(base::cat("|---|---|---|---|", r->sampleMinutes.map([&](double) { return std::string("---|"); }).join(""), "---|---|---|"));
  for (const auto& b : r->builds) {
    const std::string ci =
        b->low.has() && b->high.has() ? base::cat(base::toFixed(*b->low * 100, 0), " to ", base::toFixed(*b->high * 100, 0), " %") : "";
    lines.push(base::cat("| ", b->name, " | ", b->wins, "/", b->matches, " | ", base::toFixed(b->winRate * 100, 0), " % | ", ci, " | ",
                         b->priceAt.map([&](double p) { return base::toFixed(p, 0); }).join(" | "), " | ", base::toFixed(b->kills, 1), " | ",
                         base::toFixed(b->deaths, 1), " | ", base::toFixed(b->casts, 0), " |"));
  }
  return lines.join("\n");
}

}  // namespace cl::league
