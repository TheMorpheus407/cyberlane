// Measures a build against a reference group: tournaments with swapped sides, round by round, until the result
// is clear or the limit is reached. A round is one seed against every reference build on both sides. After each
// round the Wilson interval of the win rate decides: a build whose interval lies inside the unremarkable band,
// or wholly above or below it, needs no more matches. That keeps a search fast: most builds are clear early.
#include "league/search/evaluate.h"

#include "base/inexact.h"
#include "league/search/jobs.h"
#include "league/search/pool.h"
#include "league/search/stats.h"

namespace cl::league {

static double logRatio(base::Ref<TeamOutcome> mine, base::Ref<TeamOutcome> theirs);
static base::Null<SearchEvaluationStopped> verdict(base::Ref<SearchEvaluation> ev, base::Ref<EvalOptions> o);

static double logRatio(base::Ref<TeamOutcome> mine, base::Ref<TeamOutcome> theirs) {
  // A hundred Credits are added to both sides, so that a build that has bought nothing yet still has a ratio.
  const auto ratio = [&](double a, double b) {
    return base::inexact::log((a + 100) / (b + 100));
  };
  double sum = 0;
  double n = 0;
  for (double k = 0; k < mine->price.length(); k++) {
    if (mine->price[k] < 0 || theirs->price[k] < 0) continue;
    sum += ratio(mine->price[k], theirs->price[k]);
    n++;
  }
  return n > 0 ? sum / n : ratio(mine->finalPrice, theirs->finalPrice);
}

namespace {

struct Running {
  base::Ref<TeamSpec> team;
  base::Ref<SearchEvaluation> ev;
  base::Array<double> priceSum;
  base::Array<double> priceN;
  base::Array<double> refSum;
  bool done;
};
CL_FIELDS(Running, team, ev, priceSum, priceN, refSum, done);

}  // namespace

static base::Null<SearchEvaluationStopped> verdict(base::Ref<SearchEvaluation> ev, base::Ref<EvalOptions> o) {
  if (ev->interval->low > o->band->high) return SearchEvaluationStopped::above;
  if (ev->interval->high < o->band->low) return SearchEvaluationStopped::below;
  if (ev->interval->low > o->band->low && ev->interval->high < o->band->high) return SearchEvaluationStopped::inside;
  return base::none;
}

namespace {

struct EvaluateManyMeta {
  base::Ref<Running> r;
  std::string ref;
  SearchMatchRecordSide side;
};
CL_FIELDS(EvaluateManyMeta, r, ref, side);

}  // namespace

/** Evaluates all candidates, round by round. Results are in the order of the candidates. */
base::Array<base::Ref<SearchEvaluation>> evaluateMany(base::Ref<Pool> pool, base::Array<base::Ref<TeamSpec>> candidates, base::Ref<EvalOptions> o,
                                                      base::Opt<base::Fn<void(double, double)>> onRound) {
  const auto run = candidates.map([&](base::Ref<TeamSpec> team) {
    return base::make<Running>({.team = team,
                                .ev = base::make<SearchEvaluation>({.name = team->name,
                                                                    .games = 0,
                                                                    .wins = 0,
                                                                    .rate = 0,
                                                                    .interval = base::make<Interval>({.low = 0, .high = 1}),
                                                                    .rounds = 0,
                                                                    .stopped = SearchEvaluationStopped::limit,
                                                                    .records = {},
                                                                    .priceAt = {},
                                                                    .refPriceAt = {},
                                                                    .kills = 0,
                                                                    .deaths = 0,
                                                                    .casts = 0,
                                                                    .minutes = 0}),
                                .priceSum = o->sampleMinutes.map([&](double) -> double { return 0; }),
                                .priceN = o->sampleMinutes.map([&](double) -> double { return 0; }),
                                .refSum = o->sampleMinutes.map([&](double) -> double { return 0; }),
                                .done = false});
  });
  for (double round = 0; round < o->maxRounds; round++) {
    const auto active = run.filter([&](base::Ref<Running> r) { return !r->done; });
    if (active.length() == 0) break;
    if (onRound) (*onRound)(round, active.length());
    const base::Array<base::Ref<MatchJob>> jobs = {};
    const base::Array<base::Ref<EvaluateManyMeta>> meta = {};
    const double seed = o->seedBase + round;
    for (const auto& r : active) {
      for (const auto& ref : o->refs) {
        for (const auto& side : base::Array<SearchMatchRecordSide>{SearchMatchRecordSide::A, SearchMatchRecordSide::B}) {
          const auto job = base::make<MatchJob>({.map = o->map,
                                                 .mode = o->mode,
                                                 .seed = seed,
                                                 .a = side == SearchMatchRecordSide::A ? r->team : ref,
                                                 .b = side == SearchMatchRecordSide::A ? ref : r->team,
                                                 .sampleMinutes = o->sampleMinutes,
                                                 .maxMinutes = o->maxMinutes});
          if (o->coefficients) job->coefficients = o->coefficients;
          jobs.push(job);
          meta.push(base::make<EvaluateManyMeta>({.r = r, .ref = ref->name, .side = side}));
        }
      }
    }
    const auto outcomes = pool->run(jobs);
    for (double k = 0; k < jobs.length(); k++) {
      const auto metaResult = meta[k];
      const auto r = metaResult->r;
      const auto ref = metaResult->ref;
      const auto side = metaResult->side;
      const auto out = outcomes[k];
      const auto mine = side == SearchMatchRecordSide::A ? out->a : out->b;
      const auto theirs = side == SearchMatchRecordSide::A ? out->b : out->a;
      const double result = base::str(out->winner) == base::str(side)                                            ? 1
                            : out->winner == MatchOutcomeWinner::draw || out->winner == MatchOutcomeWinner::none ? 0.5
                                                                                                                 : 0;
      const auto ev = r->ev;
      ev->records.push(base::make<SearchMatchRecord>(
          {.ref = ref, .seed = seed, .side = side, .result = result, .logRatio = logRatio(mine, theirs), .minutes = out->minutes}));
      ev->games++;
      ev->wins += result;
      ev->kills += mine->kills;
      ev->deaths += mine->deaths;
      ev->casts += mine->casts;
      ev->minutes += out->minutes;
      for (double s = 0; s < mine->price.length(); s++) {
        if (mine->price[s] < 0 || theirs->price[s] < 0) continue;
        r->priceSum.set(s, r->priceSum[s] + mine->price[s]);
        r->refSum.set(s, r->refSum[s] + theirs->price[s]);
        r->priceN.set(s, r->priceN[s] + 1);
      }
    }
    for (const auto& r : active) {
      const auto ev = r->ev;
      ev->rounds = round + 1;
      ev->rate = ev->wins / ev->games;
      ev->interval = wilson(ev->wins, ev->games, o->z);
      if (ev->rounds >= o->minRounds) {
        const auto v = verdict(ev, o);
        if (v != base::none) {
          ev->stopped = *v;
          r->done = true;
        }
      }
    }
  }
  return run.map([&](base::Ref<Running> r) {
    const auto ev = r->ev;
    ev->priceAt = r->priceSum.map([&](double s, double k) { return r->priceN[k] > 0 ? s / r->priceN[k] : 0; });
    ev->refPriceAt = r->refSum.map([&](double s, double k) { return r->priceN[k] > 0 ? s / r->priceN[k] : 0; });
    if (ev->games > 0) {
      ev->kills /= ev->games;
      ev->deaths /= ev->games;
      ev->casts /= ev->games;
      ev->minutes /= ev->games;
    }
    return ev;
  });
}

}  // namespace cl::league
