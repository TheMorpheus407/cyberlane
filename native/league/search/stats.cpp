// The statistics the league needs: a confidence interval for a win rate, a one-parameter logistic fit of wins
// against price, and a small ridge regression for "which price term goes with winning more than expected".

#include "league/search/stats.h"

#include "base/inexact.h"

namespace cl::league {

/** Wilson score interval for `wins` out of `n` (draws count as half a win each before they come here). */
base::Ref<Interval> wilson(double wins, double n, double z) {
  if (n <= 0) return base::make<Interval>({.low = 0, .high = 1});
  const double p = wins / n;
  const double z2 = z * z;
  const double centre = (p + z2 / (2 * n)) / (1 + z2 / n);
  const double half = (z * base::sqrt((p * (1 - p)) / n + z2 / (4 * n * n))) / (1 + z2 / n);
  return base::make<Interval>({.low = base::max(0, centre - half), .high = base::min(1, centre + half)});
}

double sigmoid(double x) {
  return 1 / (1 + base::inexact::exp(-x));
}

/**
 * Fits P(win) = sigmoid(beta * x) to matches, where x is the logarithm of the price ratio of the two sides: with
 * equal prices the expectation is one half, and beta says how strongly spending more goes with winning. Newton's
 * method with a small ridge so that few matches cannot produce a wild slope.
 */
double fitPriceSlope(base::Array<double> x, base::Array<double> y, double ridge) {
  double beta = 0;
  for (double iter = 0; iter < 25; iter++) {
    double g = -ridge * beta;
    double h = -ridge;
    for (double i = 0; i < x.length(); i++) {
      const double p = sigmoid(beta * x[i]);
      g += (y[i] - p) * x[i];
      h -= p * (1 - p) * x[i] * x[i];
    }
    if (h == 0) break;
    const double step = g / h;
    beta -= step;
    if (base::abs(step) < 1e-9) break;
  }
  return beta;
}

/**
 * Weighted ridge regression y ~ X b without an intercept. Returns one coefficient per column. Solved by
 * Gaussian elimination with partial pivoting; the ridge keeps it regular when columns are rare or collinear.
 */
base::Array<double> ridge(base::Array<base::Array<double>> X, base::Array<double> y, base::Array<double> w, double lambda) {
  const double m = X.length() > 0 ? X[0].length() : 0;
  const base::Array<base::Array<double>> A{};
  for (double i = 0; i < m; i++) {
    A.push(base::Array<double>::filled(m + 1, 0));
    A[i].set(i, lambda);
  }
  for (double r = 0; r < X.length(); r++) {
    const auto row = X[r];
    for (double i = 0; i < m; i++) {
      if (row[i] == 0) continue;
      const double wi = w[r] * row[i];
      for (double j = 0; j < m; j++) A[i].set(j, A[i][j] + wi * row[j]);
      A[i].set(m, A[i][m] + wi * y[r]);
    }
  }
  for (double c = 0; c < m; c++) {
    double pivot = c;
    for (double r = c + 1; r < m; r++)
      if (base::abs(A[r][c]) > base::abs(A[pivot][c])) pivot = r;
    if (base::abs(A[pivot][c]) < 1e-12) continue;
    const auto tmp = A[c];
    A.set(c, A[pivot]);
    A.set(pivot, tmp);
    for (double r = 0; r < m; r++) {
      if (r == c) continue;
      const double f = A[r][c] / A[c][c];
      if (f == 0) continue;
      for (double j = c; j <= m; j++) A[r].set(j, A[r][j] - f * A[c][j]);
    }
  }
  const base::Array<double> b{};
  for (double i = 0; i < m; i++) b.push(base::abs(A[i][i]) < 1e-12 ? 0 : A[i][m] / A[i][i]);
  return b;
}

double mean(base::Array<double> v) {
  if (v.length() == 0) return 0;
  double s = 0;
  for (const auto& x : v) s += x;
  return s / v.length();
}

/** The q-quantile (0 to 1) of a list, by linear interpolation. */
double quantile(base::Array<double> v, double q) {
  if (v.length() == 0) return 0;
  const auto s = v.slice().sort([](double a, double b) { return a - b; });
  const double at = (s.length() - 1) * q;
  const double lo = base::floor(at);
  const double hi = base::min(s.length() - 1, lo + 1);
  return s[lo] + (s[hi] - s[lo]) * (at - lo);
}

}  // namespace cl::league
