// Measured rates of play: what bots reach per minute in real matches, next to what the price function assumes.
// Recharge sources are priced by "the highest rate reachable in play", basic attacks by the share of attacks
// that land on each class of target. Both were estimates in the first draft; this turns match telemetry into
// the numbers (mean, median and 90th percentile per player and match, for all players and for winners).
#include "league/rates.h"

#include "league/search/stats.h"
#include "league/telemetry.h"

namespace cl::league {

namespace {

struct MeasureRatesSeries {
  base::Array<double> all;
  base::Array<double> winners;
  std::string unit;
};
CL_FIELDS(MeasureRatesSeries, all, winners, unit);

}  // namespace

base::Ref<RatesResult> measureRates(base::Ref<Pool> pool, base::Ref<RatesOptions> o) {
  const base::Array<base::Ref<MatchJob>> jobs{};
  for (double i = 0; i < o->teams.length(); i++) {
    for (double j = i + 1; j < o->teams.length(); j++) {
      for (const auto& seed : o->seeds) {
        for (const auto& swapped : base::Array<bool>{false, true}) {
          const auto job = base::make<MatchJob>({.map = o->map,
                                                 .mode = o->mode,
                                                 .seed = seed,
                                                 .a = swapped ? o->teams[j] : o->teams[i],
                                                 .b = swapped ? o->teams[i] : o->teams[j],
                                                 .sampleMinutes = base::Array<double>{},
                                                 .maxMinutes = o->maxMinutes,
                                                 .telemetry = true});
          if (o->coefficients) job->coefficients = o->coefficients;
          jobs.push(job);
        }
      }
    }
  }
  const base::Array<base::Ref<MatchOutcome>> outcomes = pool->run(jobs);
  const base::Record<base::Ref<MeasureRatesSeries>> series{};
  const base::Array<std::string> order{};
  const auto note = [&](std::string name, std::string unit, double value, bool won) {
    if (!series.has(name)) {
      series.set(name, base::make<MeasureRatesSeries>({.all = base::Array<double>{}, .winners = base::Array<double>{}, .unit = unit}));
      order.push(name);
    }
    series[name]->all.push(value);
    if (won) series[name]->winners.push(value);
  };
  double players = 0;
  for (const auto& out : outcomes) {
    const auto t = out->telemetry;
    if (!t) continue;
    const double half = t->length() / 2;
    for (const auto& s : *t) {
      if (s->aliveSeconds < 60) continue;
      players++;
      const bool won = out->winner == (s->seat < half ? MatchOutcomeWinner::A : MatchOutcomeWinner::B);
      const double minutes = s->aliveSeconds / 60;
      const double slots = base::max(1.0, s->attackSlots);
      double landed = 0;
      for (const auto& c : TARGET_CLASSES()) landed += s->attackHits[c];
      note("basic attacks landed, share of the attacks possible", "share", landed / slots, won);
      for (const auto& c : TARGET_CLASSES())
        note(base::cat("basic attacks on ", c, ", share of the attacks possible"), "share", s->attackHits[c] / slots, won);
      for (const auto& c : TARGET_CLASSES()) note(base::cat("basic attack hits on ", c), "per minute", s->attackHits[c] / minutes, won);
      for (const auto& c : TARGET_CLASSES()) note(base::cat("Program hits on ", c), "per minute", s->programHits[c] / minutes, won);
      const double attackTotal = TARGET_CLASSES().reduce([&](double sum, std::string c) { return sum + s->attackDamage[c]; }, 0.0);
      const double programTotal = TARGET_CLASSES().reduce([&](double sum, std::string c) { return sum + s->programDamage[c]; }, 0.0);
      for (const auto& c : TARGET_CLASSES()) {
        if (attackTotal > 0) note(base::cat("share of basic attack damage on ", c), "share", s->attackDamage[c] / attackTotal, won);
      }
      if (programTotal > 0) {
        for (const auto& c : TARGET_CLASSES()) note(base::cat("share of Program damage on ", c), "share", s->programDamage[c] / programTotal, won);
      }
      note("last hits on enemy Drones", "per minute", (s->lastHitsByAttack + s->lastHitsByProgram) / minutes, won);
      if (programTotal > 0) note("last hits on enemy Drones by Programs", "per minute", s->lastHitsByProgram / minutes, won);
      note("denies", "per minute", s->denies / minutes, won);
      note("takedowns (kills and assists)", "per minute", s->takedowns / minutes, won);
      note("metres walked", "per minute", s->metres / minutes, won);
      const double pool = s->maxIntegritySeconds / s->aliveSeconds;
      for (const auto& c : base::Array<std::string>{"enemyOperative", "enemyDrone", "neutral", "structure"}) {
        note(base::cat("Integrity lost to ", c, ", in pools"), "per minute", s->damageTaken[c] / pool / minutes, won);
      }
      note("casts", "per minute", s->casts / minutes, won);
      note("engagements with enemy Operatives", "per minute", s->engagements / minutes, won);
      note("time in engagements", "share", s->engagedSeconds / s->aliveSeconds, won);
      if (s->engagements > 0) note("length of an engagement", "seconds", s->engagedSeconds / s->engagements, won);
      note("time standing still", "share", s->stillSeconds / s->aliveSeconds, won);
      note("time in cover", "share", s->coverSeconds / s->aliveSeconds, won);
    }
  }
  const auto stat = [&](base::Array<double> v) {
    return base::make<RateRowAll>({.mean = mean(v), .median = quantile(v, 0.5), .p90 = quantile(v, 0.9)});
  };
  return base::make<RatesResult>(
      {.map = o->map, .mode = o->mode, .matches = outcomes.length(), .players = players, .rows = order.map([&](std::string name) {
         const auto winners = stat(series[name]->winners);
         return base::make<RateRow>({.name = name,
                                     .unit = series[name]->unit,
                                     .all = stat(series[name]->all),
                                     .winners = base::make<RateRowWinners>({.mean = winners->mean, .median = winners->median, .p90 = winners->p90})});
       })});
}

std::string formatRates(base::Ref<RatesResult> r) {
  const auto f = [](double x) {
    return base::padStart(x >= 100 ? base::toFixed(x, 0) : x >= 10 ? base::toFixed(x, 1) : base::toFixed(x, 2), 7);
  };
  const base::Array<std::string> lines{};
  lines.push(base::cat(r->map, " ", r->mode, ": ", r->matches, " matches, ", r->players, " players (per player and match, alive at least a minute)"));
  lines.push(base::Array<std::string>{base::padEnd("", 58), "all: mean", " median", "    p90", " | winners: mean", " median", "    p90"}.join(""));
  for (const auto& row : r->rows) {
    lines.push(base::Array<std::string>{base::padEnd(base::cat(row->name, " (", row->unit, ")"), 58), "  ", f(row->all->mean), f(row->all->median),
                                        f(row->all->p90), " |         ", f(row->winners->mean), f(row->winners->median), f(row->winners->p90)}
                   .join(""));
  }
  return lines.join("\n");
}

}  // namespace cl::league
