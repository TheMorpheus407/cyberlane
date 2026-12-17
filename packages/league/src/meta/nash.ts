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

const EPS = 1e-11;

/** W - 1/2, checked: square, every entry a rate, W[i][j] + W[j][i] = 1 within `tolerance`. */
export function payoffOf(rates: number[][], tolerance = 1e-9): number[][] {
  const n = rates.length;
  if (n === 0) throw new Error("nash: the table is empty");
  for (let i = 0; i < n; i++) {
    if (rates[i].length !== n) throw new Error(`nash: row ${i} has ${rates[i].length} entries, expected ${n}`);
    for (let j = 0; j < n; j++) {
      const w = rates[i][j];
      if (!(w >= 0 && w <= 1)) throw new Error(`nash: entry ${i}, ${j} is ${w}, not a rate`);
      if (Math.abs(w + rates[j][i] - 1) > tolerance) throw new Error(`nash: entries ${i}, ${j} and ${j}, ${i} do not add up to one (${w} + ${rates[j][i]})`);
    }
  }
  return rates.map((row) => row.map((w) => w - 0.5));
}

/**
 * maximise c.z subject to M z <= b, z >= 0, with b >= 0 (so the slack basis is feasible). Returns z and the dual
 * values y of the rows. Dense tableau, Bland's rule: slow in theory, exact and never cycling on tables of a few
 * dozen rows.
 */
export function simplex(M: number[][], b: number[], c: number[]): { z: number[]; y: number[]; value: number } {
  const rows = M.length;
  const cols = c.length;
  // Tableau: rows constraints, then the objective row; columns variables, slacks, right-hand side.
  const width = cols + rows + 1;
  const t: number[][] = [];
  for (let i = 0; i < rows; i++) {
    if (b[i] < 0) throw new Error("simplex: right-hand sides must not be negative");
    const row = new Array<number>(width).fill(0);
    for (let j = 0; j < cols; j++) row[j] = M[i][j];
    row[cols + i] = 1;
    row[width - 1] = b[i];
    t.push(row);
  }
  const obj = new Array<number>(width).fill(0);
  for (let j = 0; j < cols; j++) obj[j] = -c[j];
  t.push(obj);
  const basis: number[] = [];
  for (let i = 0; i < rows; i++) basis.push(cols + i);
  for (let guard = 0; guard < 100000; guard++) {
    // Bland: the entering variable is the first with a negative reduced cost.
    let enter = -1;
    for (let j = 0; j < width - 1; j++) {
      if (t[rows][j] < -EPS) {
        enter = j;
        break;
      }
    }
    if (enter < 0) break;
    // The leaving row: smallest ratio, ties to the smallest basis index.
    let leave = -1;
    let best = Infinity;
    for (let i = 0; i < rows; i++) {
      const a = t[i][enter];
      if (a <= EPS) continue;
      const ratio = t[i][width - 1] / a;
      if (ratio < best - EPS || (Math.abs(ratio - best) <= EPS && (leave < 0 || basis[i] < basis[leave]))) {
        best = ratio;
        leave = i;
      }
    }
    if (leave < 0) throw new Error("simplex: the programme is unbounded");
    const pivot = t[leave][enter];
    for (let j = 0; j < width; j++) t[leave][j] /= pivot;
    for (let i = 0; i <= rows; i++) {
      if (i === leave) continue;
      const f = t[i][enter];
      if (f === 0) continue;
      for (let j = 0; j < width; j++) t[i][j] -= f * t[leave][j];
    }
    basis[leave] = enter;
  }
  const z = new Array<number>(cols).fill(0);
  for (let i = 0; i < rows; i++) if (basis[i] < cols) z[basis[i]] = t[i][width - 1];
  const y: number[] = [];
  for (let i = 0; i < rows; i++) y.push(t[rows][cols + i]);
  return { z, y, value: t[rows][width - 1] };
}

function normalise(v: number[]): number[] {
  let sum = 0;
  const out = v.map((x) => (x > 0 ? x : 0));
  for (const x of out) sum += x;
  if (!(sum > 0)) throw new Error("nash: the solver returned no weight at all");
  return out.map((x) => x / sum);
}

/**
 * The equilibrium mixture of the symmetric zero-sum game with win rates `rates`, exactly (up to rounding).
 * Where the equilibrium is not unique this returns one vertex of the set; `exploitability` of the result is 0
 * either way.
 */
export function nashMixture(rates: number[][]): number[] {
  const A = payoffOf(rates);
  const n = A.length;
  // Shift the payoff so that the game's value is positive: B = A + 1 has entries in [1/2, 3/2] and value 1.
  // The column player solves max 1.z with B z <= 1; the duals of that programme are the row player's
  // (the maximiser's) strategy, which is what a mixture that wins is.
  const B = A.map((row) => row.map((a) => a + 1));
  const { y } = simplex(B, new Array<number>(n).fill(1), new Array<number>(n).fill(1));
  return normalise(y);
}

/** Win rate of every pure strategy against the mixture. */
export function ratesAgainst(rates: number[][], mixture: number[]): number[] {
  return rates.map((row) => row.reduce((sum, w, j) => sum + w * mixture[j], 0));
}

/** How far the best pure answer to a mixture lies above one half (0 for an equilibrium). */
export function exploitability(rates: number[][], mixture: number[]): number {
  let best = -Infinity;
  for (const r of ratesAgainst(rates, mixture)) if (r > best) best = r;
  return best - 0.5;
}

/**
 * Multiplicative weights in self-play (Hedge against the own running mixture). The average of the weights
 * converges to an equilibrium at the rate 1 / sqrt(rounds); with the default rounds a table of twenty
 * strategies is exploitable by well under one point of win rate.
 */
export function nashByWeights(rates: number[][], rounds = 20000): number[] {
  const A = payoffOf(rates);
  const n = A.length;
  const eta = Math.sqrt((8 * Math.log(Math.max(2, n))) / rounds);
  let w = new Array<number>(n).fill(1 / n);
  const avg = new Array<number>(n).fill(0);
  for (let r = 0; r < rounds; r++) {
    for (let i = 0; i < n; i++) avg[i] += w[i] / rounds;
    const gain = A.map((row) => row.reduce((sum, a, j) => sum + a * w[j], 0));
    const next = w.map((x, i) => x * Math.exp(eta * gain[i]));
    let sum = 0;
    for (const x of next) sum += x;
    w = next.map((x) => x / sum);
  }
  return normalise(avg);
}
