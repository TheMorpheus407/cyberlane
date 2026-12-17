// The stable mixture of a symmetric zero-sum game.
//
// A population of strategies and a table of win rates W (W[i][j]: how often i beats j; W[i][j] + W[j][i] = 1,
// W[i][i] = 1/2) is a symmetric zero-sum game with the payoff A = W - 1/2. Its Nash equilibrium is a mixture x
// over the strategies that no strategy beats: every pure strategy wins at most one half against it. That
// mixture is what "a reasonable field" means from balance round 2 on: it does not depend on which builds
// somebody happened to write down, only on which ones hold their ground against all the others.
//
// Two solvers, no dependency: an exact one (linear programme, simplex with Bland's rule) and multiplicative
// weights in self-play, kept as a cross-check that the tests run against the exact one.

#include "league/meta/nash.h"

#include "base/inexact.h"

namespace cl::league {

static base::Array<double> normalise(base::Array<double> v);

constexpr double EPS = 1e-11;

/** W - 1/2, checked: square, every entry a rate, W[i][j] + W[j][i] = 1 within `tolerance`. */
base::Array<base::Array<double>> payoffOf(base::Array<base::Array<double>> rates, double tolerance) {
  const double n = rates.length();
  if (n == 0) throw base::Error("nash: the table is empty");
  for (double i = 0; i < n; i++) {
    if (rates[i].length() != n) throw base::Error(base::cat("nash: row ", i, " has ", rates[i].length(), " entries, expected ", n));
    for (double j = 0; j < n; j++) {
      const double w = rates[i][j];
      if (!(w >= 0 && w <= 1)) throw base::Error(base::cat("nash: entry ", i, ", ", j, " is ", w, ", not a rate"));
      if (base::abs(w + rates[j][i] - 1) > tolerance)
        throw base::Error(base::cat("nash: entries ", i, ", ", j, " and ", j, ", ", i, " do not add up to one (", w, " + ", rates[j][i], ")"));
    }
  }
  return rates.map([&](base::Array<double> row) { return row.map([&](double w) { return w - 0.5; }); });
}

/**
 * maximise c.z subject to M z <= b, z >= 0, with b >= 0 (so the slack basis is feasible). Returns z and the dual
 * values y of the rows. Dense tableau, Bland's rule: slow in theory, exact and never cycling on tables of a few
 * dozen rows.
 */
base::Ref<SimplexResult> simplex(base::Array<base::Array<double>> M, base::Array<double> b, base::Array<double> c) {
  const double rows = M.length();
  const double cols = c.length();
  // Tableau: rows constraints, then the objective row; columns variables, slacks, right-hand side.
  const double width = cols + rows + 1;
  const base::Array<base::Array<double>> t{};
  for (double i = 0; i < rows; i++) {
    if (b[i] < 0) throw base::Error("simplex: right-hand sides must not be negative");
    const auto row = base::Array<double>::filled(width, 0);
    for (double j = 0; j < cols; j++) row.set(j, M[i][j]);
    row.set(cols + i, 1);
    row.set(width - 1, b[i]);
    t.push(row);
  }
  const auto obj = base::Array<double>::filled(width, 0);
  for (double j = 0; j < cols; j++) obj.set(j, -c[j]);
  t.push(obj);
  const base::Array<double> basis{};
  for (double i = 0; i < rows; i++) basis.push(cols + i);
  for (double guard = 0; guard < 100000; guard++) {
    // Bland: the entering variable is the first with a negative reduced cost.
    double enter = -1;
    for (double j = 0; j < width - 1; j++) {
      if (t[rows][j] < -EPS) {
        enter = j;
        break;
      }
    }
    if (enter < 0) break;
    // The leaving row: smallest ratio, ties to the smallest basis index.
    double leave = -1;
    double best = base::Infinity;
    for (double i = 0; i < rows; i++) {
      const double a = t[i][enter];
      if (a <= EPS) continue;
      const double ratio = t[i][width - 1] / a;
      if (ratio < best - EPS || (base::abs(ratio - best) <= EPS && (leave < 0 || basis[i] < basis[leave]))) {
        best = ratio;
        leave = i;
      }
    }
    if (leave < 0) throw base::Error("simplex: the programme is unbounded");
    const double pivot = t[leave][enter];
    for (double j = 0; j < width; j++) t[leave].set(j, t[leave][j] / pivot);
    for (double i = 0; i <= rows; i++) {
      if (i == leave) continue;
      const double f = t[i][enter];
      if (f == 0) continue;
      for (double j = 0; j < width; j++) t[i].set(j, t[i][j] - f * t[leave][j]);
    }
    basis.set(leave, enter);
  }
  const auto z = base::Array<double>::filled(cols, 0);
  for (double i = 0; i < rows; i++)
    if (basis[i] < cols) z.set(basis[i], t[i][width - 1]);
  const base::Array<double> y{};
  for (double i = 0; i < rows; i++) y.push(t[rows][cols + i]);
  return base::make<SimplexResult>({.z = z, .y = y, .value = t[rows][width - 1]});
}

static base::Array<double> normalise(base::Array<double> v) {
  double sum = 0;
  const auto out = v.map([&](double x) { return x > 0 ? x : 0; });
  for (const auto& x : out) sum += x;
  if (!(sum > 0)) throw base::Error("nash: the solver returned no weight at all");
  return out.map([&](double x) { return x / sum; });
}

/**
 * The equilibrium mixture of the symmetric zero-sum game with win rates `rates`, exactly (up to rounding).
 * Where the equilibrium is not unique this returns one vertex of the set; `exploitability` of the result is 0
 * either way.
 */
base::Array<double> nashMixture(base::Array<base::Array<double>> rates) {
  const auto A = payoffOf(rates);
  const double n = A.length();
  // Shift the payoff so that the game's value is positive: B = A + 1 has entries in [1/2, 3/2] and value 1.
  // The column player solves max 1.z with B z <= 1; the duals of that programme are the row player's
  // (the maximiser's) strategy, which is what a mixture that wins is.
  const auto B = A.map([&](base::Array<double> row) { return row.map([&](double a) { return a + 1; }); });
  const auto simplexResult = simplex(B, base::Array<double>::filled(n, 1), base::Array<double>::filled(n, 1));
  const base::Array<double> y = simplexResult->y;
  return normalise(y);
}

/** Win rate of every pure strategy against the mixture. */
base::Array<double> ratesAgainst(base::Array<base::Array<double>> rates, base::Array<double> mixture) {
  return rates.map([&](base::Array<double> row) { return row.reduce([&](double sum, double w, double j) { return sum + w * mixture[j]; }, 0.0); });
}

/** How far the best pure answer to a mixture lies above one half (0 for an equilibrium). */
double exploitability(base::Array<base::Array<double>> rates, base::Array<double> mixture) {
  double best = -base::Infinity;
  for (const auto& r : ratesAgainst(rates, mixture))
    if (r > best) best = r;
  return best - 0.5;
}

/**
 * Multiplicative weights in self-play (Hedge against the own running mixture). The average of the weights
 * converges to an equilibrium at the rate 1 / sqrt(rounds); with the default rounds a table of twenty
 * strategies is exploitable by well under one point of win rate.
 */
base::Array<double> nashByWeights(base::Array<base::Array<double>> rates, double rounds) {
  const auto A = payoffOf(rates);
  const double n = A.length();
  const double eta = base::sqrt((8 * base::inexact::log(base::max(2, n))) / rounds);
  auto w = base::Array<double>::filled(n, 1 / n);
  const auto avg = base::Array<double>::filled(n, 0);
  for (double r = 0; r < rounds; r++) {
    for (double i = 0; i < n; i++) avg.set(i, avg[i] + w[i] / rounds);
    const auto gain = A.map([&](base::Array<double> row) { return row.reduce([&](double sum, double a, double j) { return sum + a * w[j]; }, 0.0); });
    const auto next = w.map([&](double x, double i) { return x * base::inexact::exp(eta * gain[i]); });
    double sum = 0;
    for (const auto& x : next) sum += x;
    w = next.map([&](double x) { return x / sum; });
  }
  return normalise(avg);
}

}  // namespace cl::league
