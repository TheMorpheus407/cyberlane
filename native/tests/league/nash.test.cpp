// The equilibrium solver on games whose solution is known.
#include "league/meta/nash.h"
#include "base/test.h"
#include "sim/math/prng.h"

namespace cl::league {

static base::Array<base::Array<double>> rates(base::Array<base::Array<double>> A);
static void close(base::Array<double> actual, base::Array<double> expected, double eps, std::string what);

/** Win rates from payoffs: W = 1/2 + A, with A antisymmetric and entries within a half. */
static base::Array<base::Array<double>> rates(base::Array<base::Array<double>> A) {
  return A.map([](base::Array<double> row) { return row.map([](double a) { return 0.5 + a; }); });
}

static void close(base::Array<double> actual, base::Array<double> expected, double eps, std::string what) {
  test::equal(actual.length(), expected.length(), what);
  for (double i = 0; i < actual.length(); i++) {
    test::ok(base::abs(actual[i] - expected[i]) <= eps, base::cat(what, ": entry ", i, " is ", actual[i], ", expected ", expected[i]));
  }
}

CL_TEST("simplex: a programme with a known optimum") {
  // maximise 3x + 5y with x <= 4, 2y <= 12, 3x + 2y <= 18: x = 2, y = 6, value 36; duals 0, 1.5, 1.
  const auto r = simplex({{1, 0}, {0, 2}, {3, 2}}, {4, 12, 18}, {3, 5});
  close(r->z, {2, 6}, 1e-9, "solution");
  close(r->y, {0, 1.5, 1}, 1e-9, "duals");
  test::ok(base::abs(r->value - 36) < 1e-9);
}

CL_TEST("rock, paper, scissors: a third each") {
  const auto W = rates({
      {0, -0.5, 0.5},
      {0.5, 0, -0.5},
      {-0.5, 0.5, 0},
  });
  close(nashMixture(W), {1.0 / 3, 1.0 / 3, 1.0 / 3}, 1e-9, "exact");
  close(nashByWeights(W), {1.0 / 3, 1.0 / 3, 1.0 / 3}, 1e-3, "multiplicative weights");
  test::ok(base::abs(exploitability(W, nashMixture(W))) < 1e-9);
}

CL_TEST("weighted rock, paper, scissors: each strategy weighs what the pair it is not part of pays") {
  // Rock beats scissors by a, scissors beats paper by b, paper beats rock by c: the equilibrium is (b, a, c) / (a + b + c).
  const double a = 0.4;
  const double b = 0.1;
  const double c = 0.25;
  const auto W = rates({
      {0, -c, a},
      {c, 0, -b},
      {-a, b, 0},
  });
  const auto expected = base::Array<double>{b, a, c}.map([&](double x) { return x / (a + b + c); });
  close(nashMixture(W), expected, 1e-9, "exact");
  close(nashByWeights(W, 200000), expected, 5e-3, "multiplicative weights");
  close(ratesAgainst(W, nashMixture(W)), {0.5, 0.5, 0.5}, 1e-9, "every strategy of the support wins one half against the mixture");
}

CL_TEST("a strategy that beats every other takes all the weight") {
  const auto W = rates({
      {0, 0.2, 0.1, 0.3},
      {-0.2, 0, 0.3, -0.1},
      {-0.1, -0.3, 0, 0.2},
      {-0.3, 0.1, -0.2, 0},
  });
  close(nashMixture(W), {1, 0, 0, 0}, 1e-9, "exact");
  close(nashByWeights(W), {1, 0, 0, 0}, 2e-2, "multiplicative weights");
}

CL_TEST("a strategy that loses to everything in the cycle gets no weight, and a clone shares its original's") {
  // Rock, paper, scissors, and a fourth that loses to all three.
  const auto W = rates({
      {0, -0.5, 0.5, 0.2},
      {0.5, 0, -0.5, 0.2},
      {-0.5, 0.5, 0, 0.2},
      {-0.2, -0.2, -0.2, 0},
  });
  close(nashMixture(W), {1.0 / 3, 1.0 / 3, 1.0 / 3, 0}, 1e-9, "dominated");
  // Two copies of rock: any split between them is an equilibrium; together they weigh a third.
  const auto C = rates({
      {0, 0, -0.5, 0.5},
      {0, 0, -0.5, 0.5},
      {0.5, 0.5, 0, -0.5},
      {-0.5, -0.5, 0.5, 0},
  });
  const auto x = nashMixture(C);
  test::ok(base::abs(x[0] + x[1] - 1.0 / 3) < 1e-9, base::cat("the two copies together: ", x[0] + x[1]));
  test::ok(base::abs(exploitability(C, x)) < 1e-9);
}

CL_TEST("random tables: the exact mixture cannot be exploited, and multiplicative weights agree with it") {
  const auto rng = sim::createPrng(7);
  for (double round = 0; round < 40; round++) {
    const double n = 2 + rng->int_(14);
    const base::Array<base::Array<double>> W{};
    for (double i = 0; i < n; i++) W.push(base::Array<double>::filled(n, 0.5));
    for (double i = 0; i < n; i++) {
      for (double j = i + 1; j < n; j++) {
        // Rates as a league measures them: multiples of one fortieth, zero and one included.
        const double w = rng->int_(41) / 40;
        W[i].set(j, w);
        W[j].set(i, 1 - w);
      }
    }
    const auto x = nashMixture(W);
    test::ok(base::abs(x.reduce([](double s, double v) { return s + v; }, 0.0) - 1) < 1e-9, "weights add up to one");
    for (const auto& v : x) test::ok(v >= 0, "no negative weight");
    test::ok(base::abs(exploitability(W, x)) < 1e-8, base::cat("round ", round, ", ", n, " strategies: exploitable by ", exploitability(W, x)));
    // The slow cross-check on every eighth table.
    if (base::mod(round, 8) != 0) continue;
    const auto y = nashByWeights(W, 20000);
    test::ok(exploitability(W, y) < 0.03, base::cat("round ", round, ": multiplicative weights exploitable by ", exploitability(W, y)));
  }
}

CL_TEST("payoffOf refuses a table that is no table of rates") {
  test::throws([&] { payoffOf({{0.5, 0.7}, {0.7, 0.5}}); }, "do not add up");
  test::throws([&] { payoffOf({{0.5, 1.2}, {-0.2, 0.5}}); }, "not a rate");
  test::throws([&] { payoffOf({}); }, "empty");
}

}  // namespace cl::league
