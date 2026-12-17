// The table of a population (who beats whom, how often) and what follows from it: the stable mixture, how
// sure it is, and how a candidate fares against it.
#include "league/meta/matrix.h"

#include "base/inexact.h"
#include "league/meta/nash.h"

namespace cl::league {

static double normal(base::Ref<sim::Prng> rng);
static double binomial(base::Ref<sim::Prng> rng, double n, double p);
namespace matrix {
static double quantile(base::Array<double> sorted, double q);
}  // namespace matrix

/** Wins and games of every bot type against every other, from match records. Types not in `types` are ignored. */
base::Array<base::Array<base::Ref<Cell>>> tableOf(base::Array<std::string> types, base::Array<base::Ref<MatchRecord>> records) {
  const base::Map<std::string, double> at;
  types.forEach([&](std::string t, double i) { at.set(t, i); });
  const auto cells = types.map([&](std::string) { return types.map([&](std::string) { return base::make<Cell>({.games = 0, .wins = 0}); }); });
  for (const auto& r : records) {
    const auto i = at.get(r->a);
    const auto j = at.get(r->b);
    if (i == base::none || j == base::none || i == j) continue;
    const auto a = r->winner == "A" ? 1 : r->winner == "B" ? 0 : 0.5;
    cells[*i][*j]->games++;
    cells[*i][*j]->wins += a;
    cells[*j][*i]->games++;
    cells[*j][*i]->wins += 1 - a;
  }
  return cells;
}

/** Win rates of a table; one half on the diagonal and for pairs that never met. */
base::Array<base::Array<double>> ratesOf(base::Array<base::Array<base::Ref<Cell>>> cells) {
  return cells.map([&](base::Array<base::Ref<Cell>> row, double i) {
    return row.map([&](base::Ref<Cell> c, double j) { return i == j || c->games == 0 ? 0.5 : c->wins / c->games; });
  });
}

/** Standard normal by Box and Muller. */
static double normal(base::Ref<sim::Prng> rng) {
  const auto u = base::max(1e-12, rng->next());
  return base::sqrt(-2 * base::inexact::log(u)) * base::inexact::cos(6.283185307179586 * rng->next());
}

/** A draw from Binomial(n, p): exact for small n, the normal approximation above. */
static double binomial(base::Ref<sim::Prng> rng, double n, double p) {
  if (n <= 60) {
    double k = 0;
    for (double i = 0; i < n; i++)
      if (rng->next() < p) k++;
    return k;
  }
  return base::max(0, base::min(n, base::round(n * p + base::sqrt(n * p * (1 - p)) * normal(rng))));
}

/**
 * A table as it could have come out as well: every pair's wins drawn again from its measured rate (pulled a
 * little toward one half, so that 40 of 40 is not taken for a certainty).
 */
base::Array<base::Array<base::Ref<Cell>>> resample(base::Array<base::Array<base::Ref<Cell>>> cells, base::Ref<sim::Prng> rng) {
  const auto n = cells.length();
  const auto out = cells.map([&](base::Array<base::Ref<Cell>> row) { return row.map([&](base::Ref<Cell> c) { return base::make<Cell>(*c); }); });
  for (double i = 0; i < n; i++) {
    for (double j = i + 1; j < n; j++) {
      const auto c = cells[i][j];
      if (c->games == 0) continue;
      const auto p = (c->wins + 0.5) / (c->games + 1);
      const auto wins = binomial(rng, c->games, p);
      out[i].set(j, base::make<Cell>({.games = c->games, .wins = wins}));
      out[j].set(i, base::make<Cell>({.games = c->games, .wins = c->games - wins}));
    }
  }
  return out;
}

namespace matrix {
static double quantile(base::Array<double> sorted, double q) {
  if (sorted.length() == 0) return 0;
  const auto pos = (sorted.length() - 1) * q;
  const auto lo = base::floor(pos);
  const auto hi = base::ceil(pos);
  return sorted[lo] + (sorted[hi] - sorted[lo]) * (pos - lo);
}
}  // namespace matrix

/** The stable mixture of a table and its uncertainty from `rounds` tables drawn again (seeded: repeatable). */
base::Ref<MixtureReport> mixtureOf(base::Array<base::Array<base::Ref<Cell>>> cells, base::Ref<sim::Prng> rng, double rounds) {
  const auto n = cells.length();
  const auto rates = ratesOf(cells);
  const auto weights = nashMixture(rates);
  const base::Array<base::Array<double>> samples;
  for (double i = 0; i < n; i++) samples.push(base::Array<double>{});
  const base::Array<double> best;
  for (double r = 0; r < rounds; r++) {
    const auto again = ratesOf(resample(cells, rng));
    const auto w = nashMixture(again);
    for (double i = 0; i < n; i++) samples[i].push(w[i]);
    best.push(0.5 + exploitability(again, weights));
  }
  for (const auto& s : samples) s.sort([&](double a, double b) { return a - b; });
  best.sort([&](double a, double b) { return a - b; });
  return base::make<MixtureReport>({
      .weights = weights,
      .against = ratesAgainst(rates, weights),
      .mean = samples.map(
          [&](base::Array<double> s) { return s.length() > 0 ? s.reduce([&](double x, double y) { return x + y; }, 0.0) / s.length() : 0; }),
      .low = samples.map([&](base::Array<double> s) { return matrix::quantile(s, 0.05); }),
      .high = samples.map([&](base::Array<double> s) { return matrix::quantile(s, 0.95); }),
      .present = samples.map(
          [&](base::Array<double> s) { return s.length() > 0 ? s.filter([&](double x) { return x >= 0.05; }).length() / s.length() : 0; }),
      .bestAgainst = base::make<MixtureReportBestAgainst>(
          {.low = matrix::quantile(best, 0.05), .median = matrix::quantile(best, 0.5), .high = matrix::quantile(best, 0.95)}),
      .rounds = rounds,
  });
}

/**
 * A candidate's win rate against a mixture, from its cells against the members: the weighted mean with the
 * interval of a stratified sample (the same sum as orders.weightedRate, on cells).
 */
base::Ref<RateAgainstMixtureResult> rateAgainstMixture(base::Array<base::Ref<Cell>> row, base::Array<double> mixture, double z) {
  double total = 0;
  for (double j = 0; j < mixture.length(); j++)
    if (row[j]->games > 0) total += mixture[j];
  if (!(total > 0)) return base::make<RateAgainstMixtureResult>({{.low = 0, .high = 1}, 0.5, 0});
  double rate = 0;
  double variance = 0;
  double games = 0;
  for (double j = 0; j < mixture.length(); j++) {
    const auto c = row[j];
    if (c->games <= 0 || mixture[j] <= 0) continue;
    const auto w = mixture[j] / total;
    rate += (w * c->wins) / c->games;
    const auto p = (c->wins + 0.5) / (c->games + 1);
    variance += (w * w * p * (1 - p)) / c->games;
    games += c->games;
  }
  const auto half = z * base::sqrt(variance);
  return base::make<RateAgainstMixtureResult>({{.low = base::max(0, rate - half), .high = base::min(1, rate + half)}, rate, games});
}

}  // namespace cl::league
