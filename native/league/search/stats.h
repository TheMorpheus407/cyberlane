// The statistics the league needs: a confidence interval for a win rate, a one-parameter logistic fit of wins
// against price, and a small ridge regression for "which price term goes with winning more than expected".

#pragma once

#include "base/base.h"

namespace cl::league {

struct Interval {
  double low;
  double high;
};
CL_FIELDS(Interval, low, high);

/** Wilson score interval for `wins` out of `n` (draws count as half a win each before they come here). */
base::Ref<Interval> wilson(double wins, double n, double z = 1.96);

double sigmoid(double x);

/**
 * Fits P(win) = sigmoid(beta * x) to matches, where x is the logarithm of the price ratio of the two sides: with
 * equal prices the expectation is one half, and beta says how strongly spending more goes with winning. Newton's
 * method with a small ridge so that few matches cannot produce a wild slope.
 */
double fitPriceSlope(base::Array<double> x, base::Array<double> y, double ridge = 1);

/**
 * Weighted ridge regression y ~ X b without an intercept. Returns one coefficient per column. Solved by
 * Gaussian elimination with partial pivoting; the ridge keeps it regular when columns are rare or collinear.
 */
base::Array<double> ridge(base::Array<base::Array<double>> X, base::Array<double> y, base::Array<double> w, double lambda);

double mean(base::Array<double> v);

/** The q-quantile (0 to 1) of a list, by linear interpolation. */
double quantile(base::Array<double> v, double q);

}  // namespace cl::league
