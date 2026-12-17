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

#pragma once

#include "base/base.h"

namespace cl::league {

/** W - 1/2, checked: square, every entry a rate, W[i][j] + W[j][i] = 1 within `tolerance`. */
base::Array<base::Array<double>> payoffOf(base::Array<base::Array<double>> rates, double tolerance = 1e-9);

struct SimplexResult {
  base::Array<double> z;
  base::Array<double> y;
  double value;
};
CL_FIELDS(SimplexResult, z, y, value);

/**
 * maximise c.z subject to M z <= b, z >= 0, with b >= 0 (so the slack basis is feasible). Returns z and the dual
 * values y of the rows. Dense tableau, Bland's rule: slow in theory, exact and never cycling on tables of a few
 * dozen rows.
 */
base::Ref<SimplexResult> simplex(base::Array<base::Array<double>> M, base::Array<double> b, base::Array<double> c);

/**
 * The equilibrium mixture of the symmetric zero-sum game with win rates `rates`, exactly (up to rounding).
 * Where the equilibrium is not unique this returns one vertex of the set; `exploitability` of the result is 0
 * either way.
 */
base::Array<double> nashMixture(base::Array<base::Array<double>> rates);

/** Win rate of every pure strategy against the mixture. */
base::Array<double> ratesAgainst(base::Array<base::Array<double>> rates, base::Array<double> mixture);

/** How far the best pure answer to a mixture lies above one half (0 for an equilibrium). */
double exploitability(base::Array<base::Array<double>> rates, base::Array<double> mixture);

/**
 * Multiplicative weights in self-play (Hedge against the own running mixture). The average of the weights
 * converges to an equilibrium at the rate 1 / sqrt(rounds); with the default rounds a table of twenty
 * strategies is exploitable by well under one point of win rate.
 */
base::Array<double> nashByWeights(base::Array<base::Array<double>> rates, double rounds = 20000);

}  // namespace cl::league
