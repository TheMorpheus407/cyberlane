// The equilibrium solver on games whose solution is known.
import assert from "node:assert/strict";
import { test } from "node:test";
import { createPrng } from "@cyberlane/sim";
import { exploitability, nashByWeights, nashMixture, payoffOf, ratesAgainst, simplex } from "../src/meta/nash.ts";

/** Win rates from payoffs: W = 1/2 + A, with A antisymmetric and entries within a half. */
function rates(A: number[][]): number[][] {
  return A.map((row) => row.map((a) => 0.5 + a));
}

function close(actual: number[], expected: number[], eps: number, what: string): void {
  assert.equal(actual.length, expected.length, what);
  for (let i = 0; i < actual.length; i++) assert.ok(Math.abs(actual[i] - expected[i]) <= eps, `${what}: entry ${i} is ${actual[i]}, expected ${expected[i]}`);
}

test("simplex: a programme with a known optimum", () => {
  // maximise 3x + 5y with x <= 4, 2y <= 12, 3x + 2y <= 18: x = 2, y = 6, value 36; duals 0, 1.5, 1.
  const r = simplex(
    [
      [1, 0],
      [0, 2],
      [3, 2],
    ],
    [4, 12, 18],
    [3, 5],
  );
  close(r.z, [2, 6], 1e-9, "solution");
  close(r.y, [0, 1.5, 1], 1e-9, "duals");
  assert.ok(Math.abs(r.value - 36) < 1e-9);
});

test("rock, paper, scissors: a third each", () => {
  const W = rates([
    [0, -0.5, 0.5],
    [0.5, 0, -0.5],
    [-0.5, 0.5, 0],
  ]);
  close(nashMixture(W), [1 / 3, 1 / 3, 1 / 3], 1e-9, "exact");
  close(nashByWeights(W), [1 / 3, 1 / 3, 1 / 3], 1e-3, "multiplicative weights");
  assert.ok(Math.abs(exploitability(W, nashMixture(W))) < 1e-9);
});

test("weighted rock, paper, scissors: each strategy weighs what the pair it is not part of pays", () => {
  // Rock beats scissors by a, scissors beats paper by b, paper beats rock by c: the equilibrium is (b, a, c) / (a + b + c).
  const a = 0.4;
  const b = 0.1;
  const c = 0.25;
  const W = rates([
    [0, -c, a],
    [c, 0, -b],
    [-a, b, 0],
  ]);
  const expected = [b, a, c].map((x) => x / (a + b + c));
  close(nashMixture(W), expected, 1e-9, "exact");
  close(nashByWeights(W, 200000), expected, 5e-3, "multiplicative weights");
  close(ratesAgainst(W, nashMixture(W)), [0.5, 0.5, 0.5], 1e-9, "every strategy of the support wins one half against the mixture");
});

test("a strategy that beats every other takes all the weight", () => {
  const W = rates([
    [0, 0.2, 0.1, 0.3],
    [-0.2, 0, 0.3, -0.1],
    [-0.1, -0.3, 0, 0.2],
    [-0.3, 0.1, -0.2, 0],
  ]);
  close(nashMixture(W), [1, 0, 0, 0], 1e-9, "exact");
  close(nashByWeights(W), [1, 0, 0, 0], 2e-2, "multiplicative weights");
});

test("a strategy that loses to everything in the cycle gets no weight, and a clone shares its original's", () => {
  // Rock, paper, scissors, and a fourth that loses to all three.
  const W = rates([
    [0, -0.5, 0.5, 0.2],
    [0.5, 0, -0.5, 0.2],
    [-0.5, 0.5, 0, 0.2],
    [-0.2, -0.2, -0.2, 0],
  ]);
  close(nashMixture(W), [1 / 3, 1 / 3, 1 / 3, 0], 1e-9, "dominated");
  // Two copies of rock: any split between them is an equilibrium; together they weigh a third.
  const C = rates([
    [0, 0, -0.5, 0.5],
    [0, 0, -0.5, 0.5],
    [0.5, 0.5, 0, -0.5],
    [-0.5, -0.5, 0.5, 0],
  ]);
  const x = nashMixture(C);
  assert.ok(Math.abs(x[0] + x[1] - 1 / 3) < 1e-9, `the two copies together: ${x[0] + x[1]}`);
  assert.ok(Math.abs(exploitability(C, x)) < 1e-9);
});

test("random tables: the exact mixture cannot be exploited, and multiplicative weights agree with it", () => {
  const rng = createPrng(7);
  for (let round = 0; round < 40; round++) {
    const n = 2 + rng.int(14);
    const W: number[][] = Array.from({ length: n }, () => new Array<number>(n).fill(0.5));
    for (let i = 0; i < n; i++) {
      for (let j = i + 1; j < n; j++) {
        // Rates as a league measures them: multiples of one fortieth, zero and one included.
        const w = rng.int(41) / 40;
        W[i][j] = w;
        W[j][i] = 1 - w;
      }
    }
    const x = nashMixture(W);
    assert.ok(Math.abs(x.reduce((s, v) => s + v, 0) - 1) < 1e-9, "weights add up to one");
    for (const v of x) assert.ok(v >= 0, "no negative weight");
    assert.ok(Math.abs(exploitability(W, x)) < 1e-8, `round ${round}, ${n} strategies: exploitable by ${exploitability(W, x)}`);
    // The slow cross-check on every eighth table.
    if (round % 8 !== 0) continue;
    const y = nashByWeights(W, 20000);
    assert.ok(exploitability(W, y) < 0.03, `round ${round}: multiplicative weights exploitable by ${exploitability(W, y)}`);
  }
});

test("payoffOf refuses a table that is no table of rates", () => {
  assert.throws(() => payoffOf([[0.5, 0.7], [0.7, 0.5]]), /do not add up/);
  assert.throws(() => payoffOf([[0.5, 1.2], [-0.2, 0.5]]), /not a rate/);
  assert.throws(() => payoffOf([]), /empty/);
});
